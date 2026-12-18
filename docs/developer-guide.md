# Developer guide

## Layout

| Path | What |
|---|---|
| `avr-firmware/src/` | ATmega16 firmware: the link slave (`link.c`), the protocol core (`proto.c`, host-tested), the output loops (`dds_loops.h`), HS (`hs.c`), the X9C lines (`x9c.c`) and the wave tables. |
| `cyd-firmware/lib/proto` | Link frames, CRC-8 and hex. |
| `cyd-firmware/lib/pots` | X9C position tracking. Positions start unknown, and a failed step makes them unknown again. |
| `cyd-firmware/lib/instrument` | The instrument model: state, limits, the nominal level model, the pot safety order, presets and the sweep. |
| `cyd-firmware/lib/scpi` | The SCPI parser and error queue. |
| `cyd-firmware/lib/commands` | The SCPI command table bound to the instrument, plus `DIAG:`. `version.h` holds the CYD version. |
| `cyd-firmware/lib/lineio` | Splits transport bytes into lines: telnet stripping, block pass-through, the length cap. |
| `cyd-firmware/lib/update` | The release manifest, version order, download checks (size, SHA-256) and the heap check before TLS. |
| `cyd-firmware/lib/avrupd` | Writing an AVR application through its bootloader. Its test runs the real bootloader code. |
| `cyd-firmware/web/` | The web page (embedded gzipped by `scripts/embed_web.py`); tests in `web/test/`. |
| `avr-firmware/src/boot/` | The ATmega16 bootloader: `bootproto.c` (host-tested) and `boot.c` (SPM, start-up). |
| `cyd-firmware/src/` | Device glue: `link.cpp` (software SPI master), `net.cpp` (Wi-Fi, setup hotspot, mDNS), `tcp.cpp` (port 5025), `store_nvs.cpp` (presets), `main.cpp`. |
| `bench/` | The Python harness: `dds.py` (SCPI client), `rigol.py` (DS1052E), run scripts `phase*_*.py`, `tests/`. |

Everything under `cyd-firmware/lib` is plain C++17 with no Arduino calls, and is unit-tested on the host. Code
that needs the hardware lives in `cyd-firmware/src`.

## Build and test

```sh
make -C avr-firmware test                       # host tests: the AVR protocol core and the bootloader
make -C avr-firmware all image boot boot-size   # main.hex, main.bin, boot.hex (writing the chip needs the owner)
cd cyd-firmware && ~/.platformio/penv/bin/pio test -e native   # host tests of lib/*
cd cyd-firmware && ~/.platformio/penv/bin/pio run -e cyd -t upload
.venv/bin/python -m pytest bench scripts cyd-firmware/web/test   # harness, release scripts, web page
```

## Hardware runs

Each script writes `bench/runs/<name>/run.jsonl`, `report.md` and `points.csv`. Running it again with the same
`--run` name picks up where it stopped. The CYD's port is found automatically (`/dev/cu.usbserial-*`), and so is
the scope (the first Rigol).

| Script | Checks |
|---|---|
| `phase1_soak.py [--cycles N]` | Link soak: PING, SET_INC, RUN and STATUS, with an abort test every 500 cycles. |
| `phase1_freq.py` | Frequency accuracy, 1 Hz to 250 kHz, for the sine and HS outputs. |
| `phase1_shape.py` | Wave shapes against the tables, as RMS error. |
| `phase3_scpi.py` | SCPI round trips, error codes, presets, output and sweep on the scope, 1000 random commands. |
| `ui_check.py` | The touchscreen, through `DIAG:TOUCH` and screenshots. |
| `update_check.py` | Update over USB: installs the `cyd_otatest` image, checks it boots and is marked valid, an aborted install, refused files, a forced rollback, then back to the normal image. About 15 minutes. Build both first: `pio run -e cyd -e cyd_otatest`. |

The scope probe on CH1 goes on the DAC node: the junction of R18 and R20, before the output stage.

## Flash layout (CYD, 4 MB)

| Partition | Offset | Size |
|---|---|---|
| nvs | 0x9000 | 20 KB (Wi-Fi credentials, presets, touch calibration) |
| otadata | 0xE000 | 8 KB |
| ota_0 | 0x10000 | 1.875 MB |
| ota_1 | 0x1F0000 | 1.875 MB |
| coredump | 0x3D0000 | 64 KB |

## Updates and releases

**Releases.** Bump `CYD_VERSION` (`cyd-firmware/lib/commands/version.h`) and, if the AVR changed, `FW_MAJOR`/
`FW_MINOR` (`avr-firmware/src/proto.h`). Write `docs/releases/<version>.md`, then tag `v<version>` (or
`v<version>-rcN` for a pre-release). `.github/workflows/release.yml` runs every test, checks the versions match the
tag (`scripts/check_versions.py`), builds, attaches the files, and attaches `cyd-dds-release.json`
(`scripts/release_manifest.py`) last, because the CYD reads it to find the rest.

**Where the CYD looks.** `-DCYD_REPO=\"halucinatedhex/OpenDDS\"` in `platformio.ini` sets the GitHub repository:
Check now fetches `https://github.com/halucinatedhex/OpenDDS/releases/latest/download/cyd-dds-release.json`.
Without the flag, Check now says no source is set. `SYST:UPD:URL "http://<mac>:8000/cyd-dds-release.json"` (over USB) points one
CYD at a manifest you serve yourself (`python3 -m http.server` in a folder with the manifest and its files),
for testing before a release.

**USB only.** Setting the developer URL, the USB update and FAILNEXT are refused over TCP and the web page
(-203): port 5025 has no password, and an image from anywhere but the release source must need physical access.

**Over USB.** `SYST:UPD:LOC:BEG <size>,"<sha256>"[,AVR]`, then the image in blocks with `SYST:UPD:LOC:DATA`
(1 KB each, confirmed with `*OPC?`), then `SYST:UPD:LOC:END`. `bench/update_check.py` has a `send_image` helper.
A CYD image goes through the same OTA checks and rollback as a network one; at 115200 baud it takes about 3.5
minutes.

**Rollback.** The bootloader has rollback on. A new image boots pending-verify; `src/updater.cpp` marks it valid
once the AVR link has run and the touch and web UIs are up, or rolls back after 60 s. Flashing over USB with
esptool leaves the image's state `UNDEFINED`, which never rolls back.

**Memory.** HTTPS needs about 40 KB of contiguous heap. `upd::room` refuses a check or an install, with the
reason, when the largest free block is smaller, rather than failing halfway through.

**AVR updates.** The CYD sends ENTER_BOOT; the application writes EEPROM[511] = 0xB0 and resets through the
watchdog; the bootloader sees the flag and waits. The CYD erases the trailer page first, writes the image a page
(two 64-byte chunks) at a time, writes the trailer, compares the CRC and sends BOOT_RUN. A chunk repeated after a
lost reply is accepted and ignored. Until the trailer is written the application is invalid, so a cut-off update
leaves the bootloader waiting rather than starting half an application.

## Rules worth knowing

- One task owns the instrument. Arduino `loop()` polls serial, TCP, the web server and the sweep tick, and nothing
  else calls `Instrument`.
- POT_STEP is never retried. A lost reply could mean the steps already happened. After any pot failure, the next
  level change homes the amplitude pot first.
- Writing the ATmega16 (flash, fuses or bootloader) needs the owner's explicit approval each time.
