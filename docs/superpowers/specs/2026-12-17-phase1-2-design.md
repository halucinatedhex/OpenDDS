# Phases 1–2 design: CYD ↔ ATmega16 link, pass-through firmware, X9C pots, scope harness

Status: **approved by the owner 2026-12-17**; GPL-3.0 accepted for the AVR fork. Revised the same day: CYD uses headers only, and the ATmega16 drives the X9Cs through the freed button lines (owner's choice). Board facts come from `docs/phase0-checklist.md`; decisions so far
are in `docs/decisions.md`. The kickoff brief is `dds-cyd-kickoff.md`.

## Intent

Turn the AVR DDS V2.0 kit into an instrument controlled by the CYD, with as little change to the DDS board as possible,
and get automated scope testing running early so most later work happens without the owner at the bench.
Phase 1 proves the link and gives the PC control of the generator through the CYD. Phase 2 adds the digital pots and
a calibration harness that measures with the Rigol.

## Goals

- **Phase 1:**
  - The PC sends commands over the CYD's USB serial port. The CYD passes them to the ATmega16 over the JP10 header.
  - Frequency, waveform, run/stop and the HS output are all controllable.
  - A Python harness drives the scope and checks the results automatically.
- **Phase 2:**
  - Two X9C503s replace the amplitude and offset pots. The ATmega16 steps them on the CYD's command; the CYD decides every position.
  - Calibration tables are measured with the scope and stored on the CYD.
  - An accuracy report covers random settings.
  - The CYD firmware enforces the ±5 V output limit.

## Non-goals (later phases)

- SCPI (phase 3)
- The LVGL touch UI (phase 4)
- The web UI and over-the-air updates (phase 5)
- The CYD resetting or reflashing the ATmega16 (phase 5; it needs a RESET line, planned on IO21 with the backlight fixed on)

Phase 1–2 use the USBasp for the ATmega16. Sweep and burst in the AVR are also deferred.

## Anti-goals (failure even if it works)

- Extra solder joints on the DDS board beyond the JP10 header, the X9C board in the pot footprints, and its
  control/power wires to three button footprints and one 5 V point.
- Any state in which the X9C terminals can exceed ±5 V: at power-up, while settings change, with the CYD off, or
  when someone presses a button.
- A harness that needs babysitting: a flaky scope reading must retry or skip, never hang or record garbage.

## Constraints (measured)

| Fact | Consequence |
|---|---|
| JP10 = standard 10-pin ISP; PB4/SS not connected | No hardware SPI slave: software-clocked link on SCK/MOSI/MISO |
| RESET pulled to 5 V by 12 kΩ | Not wired to the CYD in phases 1–2 (USBasp programs the AVR). Later: open-drain via a diode, never driven high |
| Chip locked (lock 0xFC); fuses lfuse 0xFF, hfuse 0xD9 | First flash erases the stock firmware for good (owner approves at that moment) |
| Op-amp rails ≈ +12 V / −10.6 V (12 V adapter) | X9C (±5 V) limits the output to ±5 V; firmware guards it |
| Running on 12 V until a 9 V adapter turns up | A plain ICL7660 is rated for 10.5 V maximum; swap to 9 V when one is available |
| R18 = R20 = 100 kΩ, R19 = 1 kΩ, R21 = 15 kΩ | `V1 = 2·Voff − Vdac`, `Vout = −G·V1`, `G = Rwb / (15k + Raw)` |
| CYD = ESP32-2432S028R, 4 MB flash, no PSRAM; CH340 needs ≤ 115200 baud for long reads | Arduino-ESP32 under PlatformIO (already on this Mac) |
| CYD header pins: CN1 (22, 27, 3.3 V, GND), P3 (21 = backlight, 22, 35 input-only, GND) | Link on 22/27/35; nothing soldered on the CYD and no SD sniffer |
| Buttons PD0–PD4 are free once the CYD is the UI; their footprints sit next to the pots; each button shorts its line to GND | The ATmega16 drives the X9Cs on PD2–PD4, open-drain style, so a pressed button can never short a driven-high pin |
| AVR 3.3 V input margin: VIH = 0.6·VCC = 3.0 V at 5 V | Owner tries without a buffer; the link soak test checks it |

## Approaches considered

**Link (owner agreed to the ISP-header route in the brief; software clocking is my call, forced by PB4):**
1. *Software-clocked link on the ISP pins* (chosen). No board change. The output loop's exit test becomes
   `sbis PINB,7`: the CYD raising SCK stops it. Same 1 cycle as the original `sbis SPCR,2`, so loop timing is unchanged.
2. Hardware SPI slave: needs a bodge wire from TQFP pin 44 to GND. Faster, but nothing needs the speed.
3. UART on the DOWN button pad: needs a wire on the board and gives up the ISP route for CYD programming.

**Pots (owner chose X9C503, ordered):** X9C503 for both pots (no negative supply needed). AD5262 and DS1267B were
rejected because each needs a wire to the −5 V rail, and the TPL0501 is single-supply. See `decisions.md`.

**Who drives the X9Cs (owner chose C, 2026-12-17):** the CYD's headers offer only two outputs (22, 27) and one input (35).
- A. CYD drives them, with the link through a microSD sniffer in the SD slot. Needs a sniffer.
- B. CYD drives them, with three wires soldered to the CYD's RGB LED pins.
- *C. The ATmega16 drives them through three freed button lines* (chosen). The CYD uses headers only, and the X9C logic
  runs at 5 V. The CYD can't reset the AVR until a RESET line is added (phase 5).

**X9C control (my call):** CS tied low, a separate INC per pot, shared U/D. The X9C moves only on INC edges and never
stores (storing needs a CS rising edge), so each power-up recalls the same, known-safe position.

## Hardware

### CYD ↔ JP10 cable (no adapter board needed; a few parts in the cable or on a scrap of perfboard)

| Signal | Path |
|---|---|
| SCK | CYD GPIO22 (CN1) → JP10-7 directly. 10 kΩ pull-down to GND so a floating CYD pin can't stop the output loop |
| MOSI | CYD GPIO27 (CN1) → JP10-1 directly |
| MISO | JP10-9 → 10 kΩ → CYD GPIO35 (P3, input-only), 20 kΩ from GPIO35 to GND (5 V → 3.3 V) |
| RESET | JP10-5 not connected in phases 1–2 |
| 5 V | JP10-2 not connected (the CYD runs from its own USB; never join the two 5 V supplies) |
| GND | JP10-4 ↔ CN1 GND |

- **No level buffer (owner's call):** CYD 3.3 V drives the AVR inputs directly. The AVR's guaranteed input-high level
  is 3.0 V at 5 V, so the margin is about 0.3 V. That usually works; the phase 1 link soak test is the check. If it
  shows bit errors, add a 74AHCT125 on SCK and MOSI, powered from JP10-2.
- **While the CYD boots or is off:** the pull-down keeps SCK low, so the AVR carries on (idle, or running its last
  waveform). The X9Cs don't move, because only the AVR drives them.
- Unplug the CYD cable when the USBasp is on JP10.

### X9C board (in the pot footprints)

- Two X9C503s on a small perfboard. Pins go down into the R23/R24 holes, which are empty since the pots came out.
  Hole pitch and spacing are to be measured when the parts arrive.

| X9C | VL | VW | VH |
|---|---|---|---|
| Amplitude (R23) | pad 3 (output) | pad 2 | pad 1 (R21 side) |
| Offset (R24) | pad 1 (GND) | pad 2 | via **47 kΩ** to pad 3 (1 kΩ to 5 V) |

- **Control, from the ATmega16 through the button footprints** (the X9C board's wires go into the pads of the
  removed buttons, or onto the pads of fitted ones):

  | X9C line | AVR pin | Button |
  |---|---|---|
  | U/D (both) | PD2 | START/STOP |
  | INC_A | PD3 | RIGHT |
  | INC_O | PD4 | UP |
  | GND | – | the GND side of any of those buttons |

  PD0/PD1 (DOWN/LEFT) stay free; they are the AVR's UART, useful for debugging.
- **Open-drain drive:** the AVR only ever drives these lines low, or releases them to its internal pull-up for a high.
  A pressed button then just pulls the line low; it can never short a driven-high pin. Each line has a 220 kΩ pull-down
  on the X9C board, so it reads low while the AVR is in reset. That's weak enough that the internal pull-up (20–50 kΩ)
  still gives at least 4 V. INC pulses are slow (≥ 10 µs per edge) to allow for the pull-up's rise time.
- **All lines idle low.** A step is: release INC (rises), wait, drive it low (the falling edge steps). Because INC and U/D
  are already low at rest, pressing a button does nothing. A press during a step can only lose a step or step down,
  which lowers gain or offset: the safe direction. The CYD re-homes the pots whenever it isn't sure of their position.
- CS of both tied to GND. VCC: 5 V from a nearby 5 V point (LCD header pin 2, or the 5 V end of R19), chosen at the bench.
  This is the one extra joint beyond the footprints.
- Tap p = 0 is at VL. Amplitude: G = (p/99·50k) / (15k + (1 − p/99)·50k), from 0 at p = 0 up to 3.3 at p = 99.
  G ≤ 1 for p ≤ 64. Offset: Voff ≈ p/99 · 2.55 V.
- With this wiring, stepping "down" always lowers the gain or the offset, so homing (100 downs) is always safe.
- Tying CS permanently low is unusual. Before building the board, check it on the bench: step a loose X9C up and down
  with CS grounded, measuring with a meter, and confirm the position survives a power cycle unchanged.
- A 2-pin jumper per X9C lets CS be lifted to 5 V through 10 kΩ, for the one-time "store a safe power-up position"
  step if the factory position isn't safe (check the factory positions with a meter on arrival).

### Parts to buy (in addition to the X9C503s)

- 10-way IDC socket + ribbon (CYD end: Dupont leads to CN1/P3)
- 10 kΩ ×2, 20 kΩ ×1, 47 kΩ ×1, 220 kΩ ×3
- Perfboard and pin headers

Not needed now: the 74AHCT125, the 2N7002 and the microSD sniffer. Later (phase 5): a 1N4148 for RESET on IO21.

## ATmega16 firmware (`avr-firmware/`)

- **Fork of avr_dds_20 (GPL-3.0, so the fork is GPL-3.0 too).** Built with PlatformIO's avr-gcc 7.3 and a plain
  Makefile, flashed with the USBasp.
- **Keep:**
  - the cycle-counted output loops (`signalOut`, `signalWithSyncOut`, noise), with the exit test changed to `sbis PINB,7`
  - the flash wave tables
  - the HS output (Timer1 on PD5)
  - the LCD library
- **Remove:** menus, button handling (INT0–2 disabled), EEPROM settings and sweep.
- **Add:** the X9C driver on PD2–PD4 (open-drain, idle low, as above). It steps on command and doesn't track positions.
- **Wave table:** 256 bytes in RAM, 256-byte aligned. The loop's Z pointer high byte is the table page.
- **LCD:** shows text sent by the CYD (2 × 16 characters). The AVR has no menus.

### Link protocol

Software-polled on the AVR; the CYD is the clock master at 100 kHz by default (works up to about 200 kHz).

1. **Attention:** with the line idle (SCK low), the CYD raises SCK. The running output loop exits within one loop pass
   (10–15 cycles). If the AVR is idle, its main loop sees it too.
2. **Ready:** the AVR raises MISO. The CYD waits up to 1 ms, then lowers SCK.
3. **Request:** bytes go MSB first in SPI mode 0. The AVR samples MOSI on SCK rising edges and changes MISO after
   falling edges. Frame: `0xA5, cmd, len, payload[len], crc8`.
4. **Busy:** while the AVR works, it holds MISO low. It raises MISO when the reply is ready. No clocks run meanwhile.
5. **Reply:** the CYD clocks out `status, len, payload[len], crc8`. On a CRC error the CYD retries up to 3 times.
6. **Resume:** the AVR goes back to the output loop if it was running. The output pauses for the length of the
   exchange (about 1 ms for a frequency change, about 25 ms for a table load).

| cmd | Payload → reply | Purpose |
|---|---|---|
| PING | – → version, build id | link check |
| SET_INC | 4-byte phase increment | frequency. f = inc · 16 MHz / (cycles · 2³²); the CYD computes it (10 cycles, 15 with sync). Check the accumulator width against avr_dds_20's own frequency code |
| SEL_WAVE | id | copy a built-in table (sine, square, triangle, ramp up/down, ECG, noise mode) into RAM |
| LOAD_TABLE | offset, ≤ 64 bytes | arbitrary waveform, in 4 chunks |
| RUN | mode (plain / HS sync) | start the output loop |
| STOP | idle DAC value | stop; PORTA holds the given value |
| SET_DAC | value | DC level while stopped (used by calibration) |
| SET_HS | prescaler, OCR1A | HS square output frequency (0 = off) |
| POT_STEP | pot (A/O), direction, count (1–127) | step an X9C. Allowed while running; the output loop stops for the duration (≈ 2 ms per 100 steps) |
| LCD | row, 16 characters | status text |
| STATUS | – → running, mode, inc, errors | diagnostics |

## CYD firmware, phase 1–2 (`cyd-firmware/`)

- PlatformIO, Arduino-ESP32, `esp32dev` board. No Wi-Fi yet.
- The link driver runs in one FreeRTOS task, with bit-banged GPIO and interrupts only briefly masked per bit.
- **USB serial at 115200, text lines (temporary; SCPI replaces this in phase 3):**
  - `LINK <hex frame>` → `OK <hex reply>` | `ERR <reason>`
  - `POT A|O <0..99>` (homes on first use, then sends POT_STEP)
  - `POTHOME`
  - `INFO`
- The screen shows link status and the last command (TFT_eSPI or LovyanGFX). The ILI9341/ST7789 question is
  settled from the owner's yultrachron project or by trying both.
- **Pot positions:** the CYD tracks them (the X9C has no readback). It homes both at boot, amplitude first, then
  offset (POT_STEP down 100), and again after any link error during a pot change.
- **Output-safety guard (phase 2):** each change is checked against the calibration tables before it is applied, and is
  refused if the predicted peak |Vout| > 4.8 V. Changes happen in this order: lower the gain, move the offset and
  table, then raise the gain.

## Bench harness (`bench/`, Python 3, `.venv`)

- **`rigol.py`:** the DS1052E/DS1102E over USB-TMC with pyvisa-py and pyusb.
  - Commands are paced at least 100 ms apart, and every query has a timeout and up to 3 retries.
  - The USB session is reopened after repeated failures.
  - Sanity checks reject 9.9E37 or `****` results, readings outside the screen, and results that change between two reads.
  - Volts/div and time/div are set for each reading, so the signal fills 6 of the 8 divisions.
  - Measurements use the scope's averaging.
- **`dds.py`:** the host side of the CYD text protocol.
- **`run.py`:** resumable runs. Each point is appended to `bench/runs/<run>/points.jsonl`. On restart, finished points
  are skipped. Each run ends with a Markdown report and a CSV.
- **Phase 1 tests:** the analog output saturates until the X9Cs are fitted, so channel 1 probes the DAC node (R-2R
  output: the DAC-side end of the 100 kΩ input resistor, R18 or R20, whichever connects to the ladder; identify it
  at the bench) and channel 2 the HS BNC.
  1. Link soak: 10,000 PING and SET_INC round trips; count retries and failures.
  2. Frequency accuracy from 1 Hz to 250 kHz, on the DAC and HS outputs, plus the crystal's ppm offset.
  3. Waveform shape for each built-in table, captured with `:WAV:DATA?` and compared with the table.
- **Phase 2 calibration**, using the model `Vout = −G(pA) · (2·Voff(pO) − k·d)` with DAC code d set by SET_DAC:
  1. At a safe offset tap, step d to get `G(pA)·k` for every amplitude tap from the slope, keeping |Vout| ≤ 4.5 V.
  2. At a known amplitude tap, get `Voff(pO)` for every offset tap from the intercept.
  3. Measure k (DAC volts per LSB) once on the DAC node.
  4. Store the tables as JSON in CYD NVS.
  5. Measure the frequency response at several gains (pot capacitance and the LM2904's speed both act).
  6. Run the accuracy check: random (frequency, amplitude, offset) within the envelope, requested vs measured
     Vpp/Vavg/frequency, reported against the scope's own ±3 % DC accuracy.

## Bring-up order

1. **Owner approves the first flash.** It erases the stock firmware for good. Fuses: hfuse 0xC9 (CKOPT on for the
   16 MHz crystal) and BOD at 4 V, lfuse 0x3F. The owner approves this too.
2. Flash the AVR fork with the USBasp. Swap to the CYD cable; PING, then the full link.
3. CYD pass-through firmware; harness phase 1 tests (overnight soak).
4. X9Cs arrive: check CS-tied-low stepping and the factory positions with a meter, build the X9C board, store safe
   positions if needed, fit it, wire PD2–PD4 and 5 V, then calibrate.

## Left to the builder

- Exact cycle counts after the edits to the loops (keep 10 and 15).
- The CRC8 polynomial (use 0x07).
- The display driver library.
- How the report is laid out.
