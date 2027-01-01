#!/usr/bin/env python3
"""Baut updates/manifest.json aus updates/sources.json.

Für jede Quelle: neuestes Release, passende Datei, Prüfsumme. Eine Kopie im Hub
(GitHub-Release "mirror-<id>") entsteht nur bei einer Lizenz, die das
Weitergeben erlaubt; sonst zeigt die Liste auf die Originaladresse.
"""
import hashlib
import json
import os
import pathlib
import subprocess
import tempfile
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
MANIFEST = ROOT / "updates" / "manifest.json"
HUB = os.environ.get("GITHUB_REPOSITORY", "snowinginside/ps4-control-hub")
TOKEN = os.environ.get("GH_TOKEN", "")
REDISTRIBUTABLE = {
    "MIT", "ISC", "BSD-2-Clause", "BSD-3-Clause", "Apache-2.0", "Unlicense", "Zlib",
    "GPL-2.0", "GPL-3.0", "LGPL-2.1", "LGPL-3.0", "AGPL-3.0", "MPL-2.0",
}


def fetch(url, api=False):
    headers = {"User-Agent": "ps-control-hub"}
    if api:
        headers["Accept"] = "application/vnd.github+json"
        if TOKEN:
            headers["Authorization"] = "Bearer " + TOKEN
    with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=120) as response:
        return response.read()


def api(path):
    return json.loads(fetch("https://api.github.com/" + path, api=True))


def pick_release(source):
    # GoldHEN veröffentlicht neue Versionen als Pre-Release
    if source.get("prereleases"):
        releases = [r for r in api(f"repos/{source['repo']}/releases?per_page=10") if not r["draft"]]
        if not releases:
            raise ValueError("keine Releases")
        return releases[0]
    return api(f"repos/{source['repo']}/releases/latest")


def pick_asset(release, source):
    keyword = source.get("keyword", "").lower()
    # Direkte Datei zuerst, sonst ein Archiv, aus dem die App sie entpackt
    for endings in ((source["ext"],), (".zip", ".7z")):
        for asset in release["assets"]:
            name = asset["name"].lower()
            if name.endswith(endings) and (keyword in name or endings != (source["ext"],)):
                return asset
    raise ValueError(f"keine passende Datei im Release {release['tag_name']}")


def mirror(source, entry, data):
    tag = "mirror-" + source["id"]
    with tempfile.TemporaryDirectory() as folder:
        path = pathlib.Path(folder) / entry["file"]
        path.write_bytes(data)
        notes = (f"Kopie von https://github.com/{source['repo']} ({entry['version']}), "
                 f"Lizenz {entry['license']}. Quellcode: "
                 f"https://github.com/{source['repo']}/tree/{entry['version']}")
        if subprocess.run(["gh", "release", "view", tag, "-R", HUB], capture_output=True).returncode:
            subprocess.run(["gh", "release", "create", tag, "-R", HUB, "--title", tag,
                            "--latest=false", "--notes", notes], check=True)
        else:
            subprocess.run(["gh", "release", "edit", tag, "-R", HUB, "--notes", notes], check=True)
        subprocess.run(["gh", "release", "upload", tag, str(path), "-R", HUB, "--clobber"], check=True)
    return f"https://github.com/{HUB}/releases/download/{tag}/{entry['file']}"


def build(source, old):
    info = api("repos/" + source["repo"])
    license_id = (info.get("license") or {}).get("spdx_id")
    release = pick_release(source)
    asset = pick_asset(release, source)
    if old and old.get("version") == release["tag_name"] and old.get("upstream") == asset["browser_download_url"] \
            and old.get("license") == license_id:
        return old
    data = fetch(asset["browser_download_url"])
    entry = {
        "version": release["tag_name"],
        "file": asset["name"],
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "source": "https://github.com/" + source["repo"],
        "upstream": asset["browser_download_url"],
        "license": license_id,
        "mirrored": license_id in REDISTRIBUTABLE,
    }
    entry["url"] = mirror(source, entry, data) if entry["mirrored"] else entry["upstream"]
    return entry


def main():
    old = json.loads(MANIFEST.read_text())["items"] if MANIFEST.exists() else {}
    items = {}
    for source in json.loads((ROOT / "updates" / "sources.json").read_text()):
        try:
            items[source["id"]] = build(source, old.get(source["id"]))
            e = items[source["id"]]
            print(f"OK  {source['id']}: {e['version']} {e['file']} Lizenz={e['license']} Kopie={e['mirrored']}")
        except Exception as error:  # eine kaputte Quelle darf die anderen nicht aufhalten
            print(f"::warning::{source['id']} ({source['repo']}): {error}")
            if source["id"] in old:
                items[source["id"]] = old[source["id"]]
    MANIFEST.write_text(json.dumps({"schema": 1, "items": items}, indent=2, ensure_ascii=False) + "\n")


if __name__ == "__main__":
    main()
