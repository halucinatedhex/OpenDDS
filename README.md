# cyd-dds

A CYD (ESP32-2432S028R) front end for the ATmega16 "AVR DDS signal generator V2.0" kit.
The CYD is the brain; the ATmega16 is a minimal waveform engine reached over the kit's JP10 ISP header.

Control it with SCPI over USB serial or TCP port 5025 (`cyd-dds.local`): see [docs/scpi.md](docs/scpi.md).
On first start, with no Wi-Fi network saved, the CYD opens a hotspot `CYD-DDS-xxxx`: join it and browse to
`http://192.168.4.1` to choose a network, or send `SYST:COMM:LAN:SSID "name","password"` over USB.

| Folder | What | Build / test |
|---|---|---|
| `avr-firmware/` | ATmega16 firmware, GPL-3.0 fork of [avr_dds_20](https://github.com/dev26th/avr_dds_20) | `make -C avr-firmware test` (host tests) · `make -C avr-firmware all` |
| `cyd-firmware/` | ESP32 firmware (PlatformIO, Arduino) | `pio test -e native` · `pio run -e cyd` |
| `bench/` | Python harness: Rigol DS1052E driver, DDS client, resumable runs | `.venv/bin/python -m pytest bench` |
| `hw/` | Photos, backups (`hw/backup/backup.sh`), ArduinoISP helper | |
| `docs/` | Board survey, decisions, designs and plans | |

Start with `docs/decisions.md`, then `docs/developer-guide.md`. Designs and plans are in `docs/superpowers/`.
Flashing the ATmega16 erases its locked stock firmware: `make -C avr-firmware flash` refuses without `CONFIRM=erase-stock`.
