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
| `cyd-firmware/src/` | Device glue: `link.cpp` (software SPI master), `net.cpp` (Wi-Fi, setup hotspot, mDNS), `tcp.cpp` (port 5025), `store_nvs.cpp` (presets), `main.cpp`. |
| `bench/` | The Python harness: `dds.py` (SCPI client), `rigol.py` (DS1052E), run scripts `phase*_*.py`, `tests/`. |

Everything under `cyd-firmware/lib` is plain C++17 with no Arduino calls, and is unit-tested on the host. Code
that needs the hardware lives in `cyd-firmware/src`.

## Build and test

```sh
make -C avr-firmware test                       # host tests of the AVR protocol core
make -C avr-firmware all                        # build build/cyd-dds.hex (flashing: see the Makefile; needs owner approval)
cd cyd-firmware && ~/.platformio/penv/bin/pio test -e native   # host tests of lib/*
cd cyd-firmware && ~/.platformio/penv/bin/pio run -e cyd -t upload
.venv/bin/python -m pytest bench                # bench harness tests (no hardware)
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

The scope probe on CH1 goes on the DAC node: the junction of R18 and R20, before the output stage.

## Flash layout (CYD, 4 MB)

| Partition | Offset | Size |
|---|---|---|
| nvs | 0x9000 | 20 KB (Wi-Fi credentials, presets, touch calibration) |
| otadata | 0xE000 | 8 KB |
| ota_0 | 0x10000 | 1.875 MB |
| ota_1 | 0x1F0000 | 1.875 MB |
| coredump | 0x3D0000 | 64 KB |

## Rules worth knowing

- One task owns the instrument. Arduino `loop()` polls serial, TCP, the web server and the sweep tick, and nothing
  else calls `Instrument`.
- POT_STEP is never retried. A lost reply could mean the steps already happened. After any pot failure, the next
  level change homes the amplitude pot first.
- Writing the ATmega16 (flash, fuses or bootloader) needs the owner's explicit approval each time.
