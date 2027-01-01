# ps4-control-hub

Payloads für PS4 Control PRO, gebaut mit [ps4-payload-dev/sdk](https://github.com/ps4-payload-dev/sdk) (GPLv3+, gilt auch für die gebauten Binaries).

Beide Dateien sind ELF (Endung `.bin` wegen der App). Nötig ist GoldHEN ab 2.4b18.8 mit aktivem BinLoader.

| Datei | Funktion |
| --- | --- |
| `payloads/fan-threshold.bin` | Setzt die Lüfter-Schwelle (55–79 °C). Bleibt bis zum Trennen vom Strom oder bis die Firmware sie neu setzt. |
| `payloads/ps4debug.bin` | Dienst der App: Temperatur, laufendes Spiel, Spiele starten/beenden (Port 9095), Cheats (Port 9096). Nicht das bekannte ps4debug. |

Bauen: `make PS4_PAYLOAD_SDK=/pfad/zum/sdk`

## Cheats (PS4)

Quelle `src/ps4/cheat.h`, Teil von `ps4debug.bin`. Schreibt GoldHEN-JSON-Cheats in das laufende Spiel, aber nur wenn die vorhandenen Bytes zum Cheat passen. Cheats mit `section`-Angabe werden nicht unterstützt. Die Dienste haben keine Anmeldung: nur im eigenen Heimnetz verwenden.

Konsolenspezifischer Code liegt in `src/ps4/` (später `src/ps5/`).

## Updates aus anderen Repos

Die Action `update-mirror.yml` prüft alle sechs Stunden die Quellen in `updates/sources.json` und schreibt `updates/manifest.json` (Version, Link, SHA-256). Die App liest diese Liste. Erlaubt die Lizenz einer Quelle das Weitergeben, liegt eine Kopie als Release `mirror-<id>` in diesem Repo, sonst zeigt der Link auf das Original.
