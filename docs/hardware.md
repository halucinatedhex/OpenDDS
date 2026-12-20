# Hardware

OpenDDS is two boards joined by four wires: the CYD (ESP32-2432S028R) is the front panel, and the kit's
ATmega16 board generates the waveform. The link uses the kit's JP10 ISP header, the same header the USBasp uses.

## Wiring

![Wiring: CYD to the DDS board's JP10 header](img/hardware-wiring.svg)

| CYD | Through | DDS board JP10 | ATmega16 |
|---|---|---|---|
| IO27 | | 1 (MOSI) | PB5, TQFP pin 1 |
| IO22 | 10 kΩ to GND on the CYD side | 7 (SCK) | PB7, TQFP pin 3 |
| IO35 | 10 kΩ in series, 20 kΩ to GND on the CYD side | 9 (MISO) | PB6, TQFP pin 2 |
| GND | | 4 (GND) | GND |

- **Leave JP10-2 (+5 V) and JP10-5 (RESET) unconnected.** Each board has its own supply (the CYD from USB, the
  DDS board from its adapter); only ground is shared. Never join the CYD's 5 V to JP10-2.
- The divider brings the AVR's 5 V MISO down to 3.3 V for IO35. MOSI and SCK need no level shifting: the AVR
  reads 3.3 V as high. A 74AHCT125 buffer was planned and found unnecessary (10 000-cycle soak, no errors).
- The pull-down keeps SCK low while the CYD resets or is unpowered, so the AVR never sees a stray transfer.
  Holding SCK high for 50 ms while the DDS board powers up keeps the AVR in its bootloader (recovery).
- JP10 sits under the LCD; a 2×5 header was soldered in for the link. Unplug the CYD's cable before plugging in
  the USBasp.
- The DDS board takes a 9 V adapter. The 7660 that makes the negative rail is rated for 10.5 V in; 12 V works but
  gives about ±11 V op-amp rails.

## Schematic

![Schematic: link, power, X9C control and output stage](img/hardware-schematic.svg)

Solid parts are as built; dashed parts are phase 2 (the X9C503 digital pots, ordered, not fitted). The board's own
amplitude and offset pots (R23, R24) are removed, so until the X9Cs go in the output stage runs open-loop and only
the DAC node and the HS output are usable. The level model and its limits are in [decisions.md](decisions.md);
calibration is in [calibration.md](calibration.md).

- **Stage 1** (LM2904 A, R18 = R20 = 100 kΩ): `V1 = 2·Voff − Vdac`.
- **Stage 2** (LM2904 B, R21 = 15 kΩ plus the amplitude pot): `Vout = −G·V1`, with
  `G = 50k·(1−x) / (15k + 50k·x)` for wiper position x (0 at R21's end).
- **Offset:** 5 V through R19 (1 kΩ) and, on the X9C adapter, 47 kΩ, so the 50 kΩ pot spans about 0–2.55 V.
- The X9C terminals are rated ±5 V, so the firmware keeps `|offset| + amplitude/2 ≤ 5 V` and moves the pots in a
  safe order (gain down, offset, gain up).

## Parts

| Part | Where | Notes |
|---|---|---|
| ESP32-2432S028R ("CYD") | front panel | ESP32-D0WD-V3, 4 MB flash, no PSRAM, 2.8" ILI9341 + XPT2046 touch |
| AVR DDS signal generator V2.0 kit | waveform | ATmega16 at 16 MHz, R-2R DAC on PORTA, LM2904, AMS1117-5.0 (U3), 7660 (U5), 1602 LCD |
| 2×5 pin header | DDS board JP10 | the link and the USBasp |
| Resistors 10 kΩ ×2, 20 kΩ | link, CYD side | SCK pull-down; MISO divider |
| X9C503 ×2, 47 kΩ | phase 2 | amplitude and offset pots on a small adapter |
| USBasp | bench | the one-time bootloader install ([install.md](install.md)) |

The diagrams are SVG; each release also attaches them (`hardware-wiring.svg`, `hardware-schematic.svg`).
