# ps4-control-hub

Payloads für PS4 Control PRO, gebaut mit [ps4-payload-dev/sdk](https://github.com/ps4-payload-dev/sdk) (GPLv3+, gilt auch für die gebauten Binaries).

Beide Dateien sind ELF (Endung `.bin` wegen der App). Nötig ist GoldHEN ab 2.4b18.8 mit aktivem BinLoader.

| Datei | Funktion |
| --- | --- |
| `payloads/fan-threshold.bin` | Setzt die Lüfter-Schwelle (55–79 °C). Bleibt bis zum Trennen vom Strom oder bis die Firmware sie neu setzt. |
| `payloads/ps4debug.bin` | Temperaturdienst auf Port 9095. Nicht das bekannte ps4debug. |

Bauen: `make PS4_PAYLOAD_SDK=/pfad/zum/sdk`

## Cheat-Dienst (PS4)

`payloads/ps4/cheat.bin` (Quelle `src/ps4/cheat.c`) läuft auf Port 9096 und schreibt GoldHEN-JSON-Cheats in das laufende Spiel. Er schreibt nur, wenn die vorhandenen Bytes zum Cheat passen. Cheats mit `section`-Angabe werden nicht unterstützt. Der Dienst hat keine Anmeldung: nur im eigenen Heimnetz verwenden. Nach dem Ruhemodus neu senden.

Neue Payloads liegen nach Konsole getrennt (`ps4/`, später `ps5/`). Die beiden älteren bleiben an ihrem Pfad, weil die App sie dort lädt.
