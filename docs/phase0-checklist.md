# Phase 0 bench checklist (one visit)

Goal: settle every hardware unknown in one sitting so later phases can run unattended.
Write readings straight into the "Result" column, or just read them out to Claude.

Pin numbers are ATmega16A **TQFP-44** pins (pin 1 is at the dot, counter-clockwise from the top view).
Useful ones: PB5 MOSI = 1, PB6 MISO = 2, PB7 SCK = 3, RESET = 4, VCC = 5/17/38, GND = 6/18/39,
PD0–PD7 = 9–16, PC0–PC7 = 19–26, PA7–PA0 = 30–37, PB0–PB4 = 40–44.

## Already known from photos (2026-12-16)

| Item | Finding |
|---|---|
| MCU | ATmega16A, TQFP-44, soldered (no socket, no interposer) |
| Op-amp | SO-8 marked ST "2904": LM2904, LM358-class (1 MHz GBW, ~0.5 V/µs slew) |
| Power | AMS1117-5.0 (U3) from the jack; 7660 charge pump (U5) for the negative rail |
| LCD | 1602 soldered on a single-row header, **covers JP10** on the component side |
| JP10 | unpopulated 2×5, pin 1 = square pad; no traces on the bottom layer (all on top, under the LCD) |
| CYD | CH340 (1A86:7523), ESP32-D0WD-V3, 4 MB flash, no PSRAM → ESP32-2432S028R; the brief's pin plan stands. Flash reads need ≤115200 baud on this port |
| Bench PC | this Mac (macOS, Apple Silicon): pyvisa-py + pyusb + libusb, no `usbtmc` |

## 1. Power off: continuity (meter in beep mode)

| # | Check | Expect | Result |
|---|---|---|---|
| 1.1 | JP10 pin 1 → TQFP pin 1 (MOSI) | beep | ✅ beep |
| 1.2 | JP10 pin 9 → TQFP pin 2 (MISO) | beep | ✅ beep |
| 1.3 | JP10 pin 7 → TQFP pin 3 (SCK) | beep | ✅ beep |
| 1.4 | JP10 pin 5 → TQFP pin 4 (RESET) | beep | ✅ beep |
| 1.5 | JP10 pin 2 → 5 V (AMS1117 tab) | beep | ✅ beep |
| 1.6 | JP10 pins 4/6/8/10 → GND | beep | ✅ beep |
| 1.7 | JP10 pin 3 → anything? | open (NC) | ✅ open (NC) |
| 1.8 | If 1.1–1.4 fail: does JP10 go to TQFP 21–24 (PC2–PC5)? | that would make it JTAG, not ISP | n/a (it is ISP) |
| 1.9 | **TQFP pin 44 (PB4 / SS)**: GND, 5 V, or nothing? | probably nothing | **NC (floating)** → software link |
| 1.10 | TQFP 40–43 (PB0–PB3), 15, 16 (PD6, PD7): connected to anything? | spare pins | ✅ all unconnected: PB0–PB3, PD6, PD7 spare |
| 1.11 | RESET (pin 4) to 5 V: resistance | ~10 kΩ (R10?) | ✅ 12 kΩ |
| 1.12 | RESET to GND: capacitor? (meter cap mode) | maybe ~100 nF | n/a |

Why 1.9 matters: the ATmega16's hardware SPI slave only works while SS is held low, and SS is not
on the ISP header. If pin 44 floats, the link uses a software (bit-banged) protocol on the same
three pins instead. That needs no board change.

## 2. Power off: pot footprints (pots already removed)

For each of the 3 pads of R23 (amplitude) and R24 (offset), find what it connects to: an op-amp pin
(1–8), 5 V, GND, or a resistor. Reference design: offset = divider from 5 V through ~100 Ω to GND,
wiper → op-amp pin 3. Amplitude = in the feedback path of the second half, wiper → op-amp pin 6.

| Pad | R23 amplitude | R24 offset |
|---|---|---|
| pad 1 (top) | resistor → op-amp (stage-1 output?) | GND |
| pad 2 (middle, wiper) | op-amp (inverting input of stage 2?) | op-amp "pin 7" (likely pin 3 counted from the wrong end, see below) |
| pad 3 (bottom) | output | via a 1 kΩ resistor to 5 V |

Powered readings (12 V adapter, pots removed, 2026-12-17):
- R24 pads top→bottom: 0 V, floating, 5 V. Matches GND / wiper → op-amp + input / 1 kΩ to 5 V.
- R23 pads top→bottom: −9.2 V, floating, +11.7 V. Both stages run open-loop with the pots out, so the outputs sit at the rails.

Open points from the 2026-12-17 trace:
- ✅ Resolved by 4.3 (pins counted 180° off, so "pin 7" is pin 3, as in the reference). R24's wiper is reported on op-amp pin 7, but R23's pad 3 is the output, and pin 7 is normally output B. Pin 7 and
  pin 3 swap if the chip is counted from the wrong end (its marking reads upside down), and pin 3 is where the
  reference design puts the offset wiper. Confirm with step 4.3: pin 8 should read +5 V and pin 4 about −5 V.
- ✅ R24's 1 kΩ goes to 5 V. The original 1 kΩ pot therefore spanned 0–2.5 V. Adapter: put 47 kΩ in series with the
  X9C503's VH so it spans 0–2.55 V with all 100 steps. But the earlier unloaded reading of 4 V on that pad means
  the "5 V" rail read 4 V then: check the jack supply voltage (AMS1117-5.0 needs ≥ 6.5 V in).
- ✅ R18 = 1003 (100 kΩ), R19 = 1001 (1 kΩ), R20 = 1003 (100 kΩ), R21 = 1502 (15 kΩ, in series with the amplitude pot).

Also for the X9C503 adapter (parts ordered):
- Hole pitch of each pot footprint (3 signal pins, plus the mounting lugs), and the spacing between R23 and R24.
- Value of the resistor in series with the amplitude pot (12 kΩ in the reference design) and of the
  feedback resistors around the first op-amp half. These set the gain curve per pot step.
- Nearest easy 5 V and GND points to the pots (the X9Cs need +5 V; draw it from the DDS board, not the CYD).

## 3. Mechanical: how the JP10 header can go in

| # | Measure | Result |
|---|---|---|
| 3.1 | Gap between the LCD PCB underside and the DDS board top (mm) | 3.32 mm |
| 3.2 | Distance from the JP10 hole row nearest the edge to the board edge (mm) | n/a: ✅ 2×5 header soldered (2026-12-17) |
| 3.3 | Does the board sit in a case or on standoffs? Clearance underneath? | |

Options this decides: a straight 2×5 header fitted from the **underside** (soldered on the underside
by sliding the plastic spacer up first), or a right-angle header on the top side under the LCD
pointing out of the board edge, if 3.1 is at least ~6 mm.

## 4. Power on (9–12 V on the jack, CYD not connected)

| # | Measure | Expect | Result |
|---|---|---|---|
| 4.1 | AVR VCC (TQFP 5) | 5.0 V | ✅ 5.0 V (12 V adapter) |
| 4.2 | 7660 output (U5 pin 5) | about −4.5 to −5 V | **−10.6 V**: the 7660 inverts the jack voltage, not 5 V |
| 4.3 | Op-amp pin 8 (V+) / pin 4 (V−) | +5 V / about −5 V | read as pin 8 = −10.6 V, pin 4 = +12 V → counted 180° off; really V+ = +12 V (jack), V− = −10.6 V. **Op-amp rails are about ±11 V, not ±5 V** |
| 4.4 | Supply current at the jack (if easy) | | |
| 4.5 | With the pots removed, any output on the BNC? | probably none | stages open-loop, outputs at the rails. Staying on the 12 V adapter for now (no 9 V to hand) |

## 5. Fit the header, then back up the chip

No USBasp to hand: use an Arduino running ArduinoISP (`hw/arduinoisp`), then `hw/backup/backup.sh /dev/cu.usbmodemXXXX`.

Fitting the 2×5 header is the one planned board change, and the backup needs it.

```
avrdude -p m16 -c <programmer> -U lfuse:r:lfuse.hex:h -U hfuse:r:hfuse.hex:h -U lock:r:lock.hex:h
avrdude -p m16 -c <programmer> -U flash:r:stock-flash-1.hex:i -U eeprom:r:stock-eeprom.hex:i
avrdude -p m16 -c <programmer> -U flash:r:stock-flash-2.hex:i   # read twice, compare
```

- If the lock byte isn't 0xFF (0x3F/0xFF on some readers), the flash is read-protected and the dump
  is junk. Then only the fuses and EEPROM are worth keeping; avr_dds_20 is the fallback image.
- Note whether **JTAGEN** is unprogrammed in hfuse. It must stay off, because the LCD uses PC2, PC4 and PC5.
- Save everything to `hw/backup/`.

**Result (2026-12-17, USBasp):** signature 1E 94 03 (ATmega16A). lfuse = 0xFF (external crystal, BOD off),
hfuse = 0xD9 (JTAG off ✅, SPIEN on, CKOPT **unprogrammed**), lock = **0xFC: read-protected**. The flash and EEPROM dumps
are the locked-chip pattern (each address echoes back as data), so the stock firmware cannot be backed up. The fuses are saved.
Fallback images: avr_dds_20 `main.hex`, or the original Scienceprog AVR DDS 2.0 hex.
Note: CKOPT unprogrammed with a 16 MHz crystal is outside the datasheet's table (it allows up to 8 MHz without
CKOPT). When we first flash our own firmware, consider hfuse 0xC9 (CKOPT on) and BOD at 4 V.
The USBasp's firmware is too old to set the ISP clock (`-B` is ignored). Its default speed works with this chip.

## 6. Plug in for automation

| # | Do | Result |
|---|---|---|
| 6.1 | Rigol USB (rear "Device" port) → this Mac; Claude checks it enumerates as 1AB1:xxxx and answers `*IDN?` | ✅ 1AB1:0588, `Rigol Technologies,DS1052E,DS1ED135214530,00.02.06.00.01` via pyvisa-py. Quirk: the VISA resource name has a trailing NUL in the serial number; use it exactly as listed |
| 6.2 | CYD stays plugged in; Claude reads chip and flash ID with esptool (read-only) | ✅ ESP32-D0WD-V3 rev 3.1, 4 MB flash, no PSRAM, MAC 48:e7:29:97:7c:d8. Previous firmware (yultrachron-cyd, built for ESP32-2432S028R) saved to `hw/backup/cyd/` |
| 6.3 | Note the scope probe setting (1× / 10×) and which channel goes to the DDS BNC | |

## Safety notes

- Don't join the CYD's USB 5 V to the DDS board's 5 V until the power plan is settled (back-feed).
- The AVR runs at 5 V. Anything it drives (MISO) needs a divider before an ESP32 pin.
