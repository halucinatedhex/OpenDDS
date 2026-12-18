# Phases 3–5 design: SCPI, touch UI, web UI, updates and docs

Date: 2026-12-17. Status: draft for the owner's approval.
Builds on: `dds-cyd-kickoff.md` (phases 3–5), `docs/superpowers/specs/2026-12-17-phase1-2-design.md`,
`docs/decisions.md`, `docs/bringup-phase1.md`.
Style and updater model: the owner's OpenOWON project (`../OWON_XDM1241`, `esp32/web/`, `esp32/src/release.c`,
`esp32/lib/relcheck/`, `docs/developer-guide.md`).

## Intent

Make the DDS a finished instrument while the X9C503s are in the post. It should be controllable from the
touchscreen, from a phone or laptop browser and from scripts (SCPI), update itself from GitHub releases, and come
with documentation. Everything here works with the hardware already on the bench. Amplitude and offset are fully
wired through, but their volts come from the nominal circuit model until phase 2 calibrates them.

## Goals

- One instrument model on the CYD that owns all state. SCPI, the touch UI and the web UI all act through it,
  so they always agree.
- SCPI over USB serial and over a raw TCP socket on port 5025, documented in `docs/scpi.md`.
- An LVGL touch UI on the 320×240 screen: frequency, waveform, amplitude, offset, output, sweep, presets, settings.
- A web UI served by the CYD, styled after OpenOWON (its themes, card layout, top bar and settings drawer), live
  on phone and desktop.
- Firmware updates from GitHub releases following OpenOWON's strategy, for the CYD and also the ATmega16.
- CI that tests and builds both firmwares and publishes a release.
- Documentation: user guide, SCPI reference, install guide, developer and release guide.

## Non-goals

- Calibration of amplitude and offset (phase 2, needs the pots).
- USBTMC (the CYD's USB is a serial chip; SCPI runs over serial).
- A hardware sweep loop on the AVR (sweeps are stepped by the CYD; see below).
- Cloud features, accounts, telemetry.

## Anti-goals (would be a failure even if it works)

- The CYD contacting GitHub, or installing anything, without the owner pressing a button.
- An update that can leave either board unbootable without a way back over the same cable.
- The output exceeding ±5 V at the X9C terminals because of a UI or SCPI path that skips the safety order.
- Two UIs showing different settings.

## Constraints

- ESP32-D0WD-V3, 4 MB flash, 320 KB RAM, **no PSRAM**. Arduino-ESP32 core 3.x (IDF 5.x). Its prebuilt
  bootloader has app rollback enabled (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`).
- CYD pins: display on HSPI (12/13/14/15/2, backlight 21), touch XPT2046 on its own pins (CLK 25, MOSI 32,
  MISO 39, CS 33, IRQ 36), link on 22/27/35. No free pins remain; RESET of the AVR is not connected.
- Link protocol v1 as built in phase 1 (frames, CRC-8, commands 0x01–0x0B). Each command briefly stops the output
  loop (about 1 ms).
- Output limit ±5 V (X9C terminal rating), with the safety order: lower gain, move offset, raise gain.
- Python 3.9 for the bench; GPL-3.0 for `avr-firmware/`.

## Approaches considered

**Build order.**
1. *SCPI and the instrument model first, then the UIs on top* (chosen). The brief makes both UIs thin layers over
   one command layer; building it first means each UI is mostly layout.
2. UIs first, SCPI later: faster to show, but each UI would grow its own state handling and need rewriting.
3. Web UI only, skip the touch UI: less work, but the brief asks for both and the CYD's screen would sit idle.

**Updates (CYD).**
1. *OpenOWON's model* (chosen): a manifest JSON attached last to each GitHub release, fetched from
   `releases/latest/download/` only when the owner presses Check now; install only on a click; size and SHA-256
   verified; rollback if the new firmware fails its health check. Proven in OpenOWON, and it meets the anti-goals.
2. Automatic check at boot: convenient, but contacts GitHub unasked.
3. Push-only (ArduinoOTA from a computer): no CI integration, needs a development machine.

**Updates (ATmega16).** RESET isn't wired, so ISP programming from the CYD is impossible.
1. *A small bootloader on the AVR that takes new firmware over the existing link* (chosen). No new wire; one
   bench visit with the USBasp to install it.
2. Run a RESET wire from a CYD RGB-LED pad (GPIO 4/16/17) and program over ISP: needs soldering on the CYD.
3. USBasp only, never over the air: no work, but AVR fixes then need the bench.

## Design

### 1. CYD software structure

```
transports:  USB serial ─┐        TCP :5025 (up to 2 clients) ─┐       web socket (page) ─┐
                         └──────────────► SCPI parser ◄─────────┴─────────────────────────┘
touch UI (LVGL) ───────────────────────────► Instrument API ◄─── SCPI handlers
                                               │  state, limits, safety order, presets, sweep stepper
                                               ▼
                               AVR link (phase 1)   settings store (NVS)   updater
```

- **Instrument API** (`lib/instrument`, host-tested): typed setters and getters for frequency, waveform, user
  table, amplitude, offset, output on/off, sweep and presets. It validates ranges, enforces the ±5 V limit and the
  safety order, converts volts to pot positions, and issues link commands. It raises a change event that the
  touch UI and the web socket subscribe to. All access goes through one FreeRTOS task (a command queue), so the
  transports and UIs never interleave link traffic.
- **SCPI parser** (`lib/scpi`, host-tested): parses lines into commands, calls the Instrument API, keeps the
  standard error queue. The same parser serves USB, TCP and the web page.
- The phase 1 text commands (`PING`, `LINK`, `POT`, `POTHOME`, `INFO`, `LINKABORT`) move under a
  `DIAGnostic:` subtree (for example `DIAG:LINK <hex>`), so the bench harness keeps working through SCPI.

### 2. SCPI command set (documented in `docs/scpi.md`)

IEEE 488.2 commons: `*IDN?` (`CYD-DDS,DDS-1,<serial>,<cyd ver>/<avr ver>`), `*RST`, `*CLS`, `*OPC?`, `*SAV n`,
`*RCL n` (n = 0–9, stored in NVS), `SYSTem:ERRor?`.

| Function | Commands |
|---|---|
| Output | `OUTPut[:STATe] ON\|OFF` |
| Frequency | `[SOURce:]FREQuency <Hz>` (units: HZ, KHZ, MHZ; MIN/MAX), 0.01 Hz–250 kHz |
| Waveform | `[SOURce:]FUNCtion SINusoid\|SQUare\|TRIangle\|RAMP\|NRAMp\|ECG\|NOISe\|USER` |
| User wave | `[SOURce:]DATA:USER <256 comma-separated 0–255>` (also IEEE definite-length binary block) |
| Amplitude | `[SOURce:]VOLTage <Vpp>`, 0–10 Vpp, limited so peak ≤ 5 V given the offset |
| Offset | `[SOURce:]VOLTage:OFFSet <V>`, limited as above |
| Sync/HS | `OUTPut:SYNC ON\|OFF` (sync pulse on the HS BNC); `[SOURce:]HS:FREQuency <Hz>`, `HS:STATe ON\|OFF`. Both use the HS BNC (PD5), so turning one on turns the other off |
| Sweep | `SWEep:STATe ON\|OFF`, `SWEep:STARt`, `SWEep:STOP`, `SWEep:TIME <s>`, `SWEep:SPACing LIN\|LOG` |
| Calibration | `CALibration:STATe?` → `NOMINAL` until phase 2 |
| Network | `SYSTem:COMMunicate:LAN:IP?`, `...:LAN:HOSTname?` |
| Diagnostics | `DIAGnostic:LINK <hex>`, `DIAG:POT A\|O,<0–99>`, `DIAG:POTHOME`, `DIAG:LINKABORT`, `DIAG:STATus?` |

Out-of-range values give an SCPI error (-222 data out of range) and change nothing. Amplitude and offset requests
that together would exceed ±5 V (`|offset| + Vpp/2 > 5`) are refused with -222, not clipped silently. So is an
offset the circuit can't reach at the current amplitude: the offset pot's range scales with the gain.

### 3. Amplitude and offset before calibration

Volts map to pot positions through the nominal model in `docs/decisions.md`
(`V1 = 2·Voff − Vdac`, `Vout = −G·V1`, `G = 50k·(1−x)/(15k+50k·x)`, offset pot span 0–2.55 V). The UIs show a
small "uncalibrated" badge and `CALibration:STATe?` answers `NOMINAL`. Phase 2 replaces the model with measured
tables behind the same API. With the pots not fitted, the AVR's POT_STEP still runs harmlessly.

### 4. Sweep

The CYD steps the frequency (SET_INC) up to 50 times a second, linear or log, over the sweep time, repeating.
Each step freezes the output for about 1 ms (a short flat spot), noted in the user guide. A glitch-free hardware
sweep in the AVR is a backlog item.

### 5. Look and feel (both UIs): OpenOWON's themes

The palettes are copied from OpenOWON's `app.css`: Bench (default), Studio, Synthwave, Paper, Phosphor, Dark and
Amber. OpenOWON's meter-specific Stock theme is left out. The theme is one setting shared by the web page and the
touchscreen. The touch UI builds an LVGL theme from the same colour values: background, card, line, text, muted,
accent, accent ink, bad.

Shared style rules from OpenOWON:
- The main reading is in a monospace font with tabular digits, and its unit is in the accent colour.
- Labels are small, spaced uppercase.
- Cards are rounded with a 1 px line.
- Choices are segmented buttons, with the selected one filled in the accent colour and its text in the
  accent-ink colour.
- Status is a coloured dot.

### 6. Touch UI (LVGL 9, 320×240 landscape, XPT2046 touch)

- **Home:**
  - top strip: brand, Wi-Fi dot, uncalibrated badge, gear;
  - large frequency reading (tap for keypad);
  - waveform segmented row (icons);
  - amplitude and offset values (tap for slider or keypad);
  - a big OUTPUT toggle.
- **Keypad:** digits, units (Hz/kHz), backspace, OK; refuses out-of-range values with a message.
- **Sweep:** start, stop, time, lin/log, on/off.
- **Presets:** 10 slots; tap to recall, long-press to save.
- **Settings:** Wi-Fi (status, start setup hotspot), theme, update (Check now, then Update), versions, touch
  calibration, screen brightness.
- Touch calibration is stored in NVS. On the first boot, a 3-point calibration runs.

### 7. Web UI (served by the CYD), modelled on OpenOWON's page

- **Top bar:** `CYD<b>DDS</b>` brand, connection dot and text, theme segmented control, gear (opens the drawer).
  Under it, a banner row for messages and the release bar.
- **Output card** (left, large):
  - a waveform row as buttons;
  - the frequency reading (editable inline, with units);
  - a side column with amplitude, offset and the uncalibrated badge;
  - a control row: OUTPUT, SYNC, HS frequency.
- **Waveform card:** a canvas preview of the current table; user-wave upload (CSV or drawn freehand on the canvas).
- **Sweep and presets card:** sweep fields and on/off; preset slots with save and recall.
- **Drawer:** Wi-Fi (status, change network, page password), Updates (status, Check now, Update button, progress,
  developer manifest URL), Firmware (CYD and AVR versions, update AVR), Calibration (state), SCPI console (type a
  command, see the reply).
- **Page password** (optional, as in OpenOWON): when set, it guards the page and its web socket. TCP port 5025
  stays open, as SCPI instruments usually are on a bench network. The user guide says so.
- **Setup page** (`/setup.html`), shown when no Wi-Fi network is stored: the CYD runs a hotspot named `CYD-DDS-xxxx`
  and the page scans and saves a network. mDNS name `cyd-dds.local`.
- The page talks to the CYD over one web socket. It sends SCPI lines and receives replies plus pushed state changes,
  so the page and the touchscreen stay in sync.
- Files live in `cyd-firmware/web/` (HTML, CSS, JS, no framework) and are gzipped into the firmware at build time.
  Layout tests run in Node, like OpenOWON's `web/test/`.

### 8. Updates (OpenOWON's strategy)

- **Manifest:** `cyd-dds-release.json`, format 1, attached **last** to each GitHub release:
  `{"format":1,"version":"0.3.0","tag":"v0.3.0","date":"…","notes":"<url>","files":[{"name","size","sha256","part"}]}`
  with parts `cyd` (`cyd-update.bin`, an OTA image) and `avr` (`avr-firmware.bin`). Other files, such as
  `cyd-full.bin` for a first install with esptool, are listed but ignored by the device.
- **Where:** `https://github.com/<owner>/<repo>/releases/latest/download/cyd-dds-release.json`, with no GitHub API.
  Pre-releases are never "latest", so they are never offered.
- **When:** only when the owner presses Check now (touch or web). Never at boot, on a timer or when Wi-Fi connects.
  A newer version shows a banner. Nothing installs until the owner presses Update.
- **Install:** HTTPS with the IDF certificate bundle. The file streams into the other OTA slot with its size and
  SHA-256 checked, then the CYD restarts into it. TLS gets a memory pool reserved at boot (OpenOWON's issue #53: a
  fragmented heap later can't fit a TLS session).
- **Rollback:** the new firmware starts in "pending verify". It marks itself valid only after its health check
  passes within 60 s: link to the AVR answers (or reports absent), UI running, web server listening. Otherwise it
  restarts and the bootloader returns to the previous slot.
- **Developer manifest URL:** settable in the drawer (http allowed) for testing release candidates from a computer.
  Files are then fetched from beside the manifest.
- **AVR update:** see section 9. The manifest carries the AVR firmware's own `avr_version` (`major.minor`, as
  PING reports it). An AVR update is offered when that differs from the AVR's PING, as a separate button after any
  CYD update. The image (about 4 KB, at most 14 KB) is downloaded into RAM and its SHA-256 checked before the
  bootloader is entered.

### 9. ATmega16 bootloader (one bench visit to install)

- A 2 KB boot section at 0x3800 (hfuse 0xC9 → 0xC8: BOOTRST programmed; BOOTSZ stays 00 = 1024 words; lfuse
  unchanged). Installed once with the USBasp, with the owner's approval at the time. The application keeps
  14 KB (it uses 4.2 KB).
- After any reset, the bootloader checks the application's length and CRC-16 (in the last 4 bytes of the
  application area, written by the build). It starts the application if they are good **and SCK is low**.
  It stays in the bootloader if the CRC is bad, or if SCK is high at power-up. The application's new link command
  `ENTER_BOOT` (0x0C) jumps to the bootloader on request.
- The bootloader speaks the same framing and handshake: `BOOT_INFO`, `BOOT_ERASE`,
  `BOOT_WRITE <chunk> <64 bytes>`, `BOOT_CRC`, `BOOT_RUN`. The chunk number is in 64-byte units, so a payload is
  1 + 64 = 65 bytes, the protocol maximum. The bootloader programs a 128-byte flash page once both halves are in.
  The CYD checks the CRC, then starts the new application.
- **Recovery:** an interrupted update leaves a bad CRC, so the AVR stays in the bootloader and the CYD can retry.
  For an application that is valid but hangs, the CYD offers "AVR recovery": it holds SCK high and asks the owner
  to power-cycle the DDS board. The USBasp is still the last resort.
- The bootloader's frame handling (page buffer, CRC, command checks) is host-tested like `proto.c`.
- The AVR firmware moves to v0.2: adds `ENTER_BOOT` and stores its CRC.

### 10. Flash layout (CYD)

| Partition | Size |
|---|---|
| nvs | 24 KB |
| otadata | 8 KB |
| ota_0 | 1.875 MB |
| ota_1 | 1.875 MB |
| coredump | 64 KB |

The AVR image is streamed through and not stored. Changing the layout wipes NVS once, which is fine: nothing is
stored yet.

### 11. CI and releases (GitHub Actions)

- Every push: AVR host tests, the AVR build, CYD native tests, the CYD build, bench pytest, web tests.
- Tag `v*`: build `avr-firmware.bin` and `avr-firmware.hex`, `cyd-update.bin` and `cyd-full.bin`. Create the
  release with notes from `docs/releases/<version>.md`, attach the files, then generate and attach
  `cyd-dds-release.json` **last** (as OpenOWON's step 5, but automated in the workflow).
- One version number for the whole project (`x.y.z`, or `x.y.z-rcN` for pre-releases), checked by a script against
  the firmwares' version constants.

### 12. Documentation

| File | Contents |
|---|---|
| `README.md` | what it is, photo, links |
| `docs/user-guide.md` | touch and web, presets, sweep, updates, limits |
| `docs/scpi.md` | the command reference, with examples (Python and `nc`) |
| `docs/install.md` | first install, wiring, Wi-Fi setup, recovering a board |
| `docs/developer-guide.md` | layout, building, tests, the bench harness, making a release |
| `docs/releases/<version>.md` | release notes |
| `docs/calibration.md` | a stub until phase 2 |

### 13. Testing

- Host tests:
  - Instrument API: limits, the safety order, volts-to-pot conversion, presets, the sweep stepper's timing
    and spacing;
  - SCPI parser: every command, units, errors, the error queue;
  - manifest parsing and version comparison (OpenOWON's rules);
  - AVR bootloader frame handling.
- Web layout and protocol tests in Node.
- Bench regression (existing harness, now through SCPI over USB and TCP): frequency, waveform, run/stop, sweep
  timing, a full OTA cycle from a local developer manifest, including a forced rollback and an AVR update with an
  interrupted-then-recovered case.

## Order of work (one plan each)

1. **Phase 3:** Instrument API, SCPI, USB and TCP transports, Wi-Fi setup, `docs/scpi.md`.
2. **Phase 4:** touch UI.
3. **Phase 5a:** web UI.
4. **Phase 5b:**
   - CYD updater, rollback and partitions;
   - CI and release;
   - AVR bootloader. The bench visit with the USBasp needs owner approval.
5. **Docs** are written alongside each phase. The user guide and install guide get a full pass at the end.

## Owner decisions still needed (asked when reached, not now)

- The GitHub repository: the name and public visibility, for example `<owner>/cyd-dds`. Creating it and pushing to
  it are outward-facing, so they are asked first. A private repo would mean storing a token on the CYD.
- Approval to install the AVR bootloader and change hfuse to 0xC8.

## Left to the builder

- Library choices:
  - a web socket server compatible with Arduino core 3.x (for example ESPAsyncWebServer from ESP32Async);
  - XPT2046 touch on a second SPI bus;
  - LVGL 9's TFT_eSPI driver.
- Fonts and icons for the 320×240 screen.
- The exact RAM budget, which must leave a contiguous block for TLS.
- Code structure inside each library.
