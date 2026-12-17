# Design decisions

## 2026-12-17: digital pots are X9C503 for both amplitude and offset (ordered)

- **Amplitude pot needs a part that handles negative voltages.** It is the feedback element of an inverting stage
  with its wiper at virtual ground, so one end is always below 0 V whatever the offset (measured −3 V to +4 V).
  That rules out single-supply parts (TPL0501, MCP41xxx), and dropping negative offset doesn't help.
- **X9C chosen over AD5262 / DS1267B.** The X9C's terminals are rated −5 V to +5 V while the chip runs from
  +5 V/GND alone, so it needs no wire to the board's −5 V rail. The dual-supply parts have 256 steps and
  absolute positioning, but each needs a VSS wire soldered to the DDS board, and the AD5262 also needs
  VSS ≤ −4.5 V from the 7660.
- **50 kΩ for both.** The offset pot is a divider feeding a high-impedance input, so its value is free as long as
  the span is restored with a series resistor (next entry). 50 kΩ matches the original amplitude pot.
- **Resolution:** 100 steps (about 3 % per step at mid amplitude). The CYD fine-tunes between pot steps by
  scaling the waveform table (amplitude) and shifting it a few LSB (offset), which costs only 1–2 % of the 8-bit range.
- **Logic:** VIH min 2 V, so the CYD drives it directly at 3.3 V. Power the X9Cs from the DDS board's 5 V.
- **Firmware notes:** up/down only, no readback. Home by stepping 100 times down. Deselect with INC low so the
  wiper isn't stored to EEPROM on every change (EEPROM writes have a limited life).

## 2026-12-17: offset X9C gets a 47 kΩ series resistor on its adapter

R24's top pad is fed from 5 V through 1 kΩ, so the original 1 kΩ pot spanned 0–2.5 V. A bare 50 kΩ X9C would span
0–4.9 V, and the top half only drives the stages into their rails. With 47 kΩ between that pad and the X9C's VH, the
span is 5 × 50 / (1 + 47 + 50) ≈ 2.55 V. X9C tolerance (±20 %) moves that between about 2.3 V and 2.8 V, which
calibration absorbs. The resistor sits on the adapter, not the DDS board.

## 2026-12-17: the analog stage runs from about ±11 V, so the X9C limits the output to ±5 V

**Accepted by the owner:** a maximum output of 10 Vpp (±5 V peak) is fine. The DDS board runs from a 9 V adapter from now on.

Measured with a 12 V adapter: op-amp V+ = +12 V (jack), V− = −10.6 V (7660 inverting the jack voltage). The brief
assumed ±5 V. The amplitude pot's output-end pad is the op-amp output itself, so it can swing nearly to ±11 V. The X9C
is rated −5 V to +5 V for operation and ±8 V absolute maximum on VH/VL.

Consequences (the X9C503s are already ordered):
- Firmware keeps |offset| + amplitude/2 ≤ 5 V peak at the output, with margin. Usable output is ±5 V, 10 Vpp at zero offset.
- When changing settings, firmware first lowers the gain, then moves the offset, then raises the gain, so no
  intermediate state exceeds the limit. X9C steps move one tap at a time, so steps between two safe settings stay safe.
- Power-up safety: each X9C recalls its stored wiper at power-on. Store a low-gain amplitude position (and a
  mid offset) once, and never store anything else. Set and store these on the bench before fitting the X9Cs.
- Stage 1 output is `2·Voff − Vdac`, which stays within about ±5 V as long as Voff ≤ 2.55 V (the 47 kΩ resistor does this),
  so the amplitude pot's input-side pad is safe. Confirm stage 1's resistor ratio on this board before fitting.
- Use a 9 V adapter: a plain ICL7660 is rated for 10.5 V maximum input, and 9 V also cuts the AMS1117's heat.
  With 9 V the rails become about ±8 V, which doesn't change the ±5 V firmware limit.

## Calibration model (confirmed by the pot-pad trace and resistor markings, 2026-12-17)

Resistors around the op-amp: R18 = R20 = 100 kΩ (stage 1 input and feedback: DAC gain −1, offset gain +2),
R19 = 1 kΩ (5 V feed to the offset pot), R21 = 15 kΩ (in series with the amplitude pot; the reference had 12 kΩ).
With the X9C503 at wiper fraction x (0 = at R21's end): `G = 50k·(1−x) / (15k + 50k·x)`, from 3.3 down to 0.
G = 1 at x ≈ 0.35, and G = 2 (10 Vpp from a full-scale, centred DAC) at x ≈ 0.13.
Any G ≤ 1 is safe for every offset, because |V1| ≤ 5 V.

Stage 1 (inverting for the DAC, non-inverting ×2 for the offset pot): `V1 = 2·Voff − Vdac`.
Stage 2 (inverting, gain set by the amplitude pot): `Vout = −G(code) · V1`.
So the amplitude pot also scales the offset. Calibrate `G(code)` and `Voff(code)` separately; don't build a 2D table.

## Proposed (pending the board survey): link over the JP10 ISP header

- The hardware SPI slave needs SS (PB4, TQFP pin 44) held low, and SS is not on the header. Unless the
  survey finds it grounded, use a software-clocked link on SCK/MOSI/MISO instead.
- The output loop's stop check changes from `sbis SPCR,2` to `sbis PINB,7`: the CYD raising SCK stops the loop.
  Same 1 cycle, so the 10-cycle loop timing doesn't change. No interrupt, no extra wire.
- JP10 sits under the LCD on the component side, so the header goes in from the underside, or right-angle if
  the LCD gap allows.

## 2026-12-17: CYD uses headers only; the ATmega16 drives the X9Cs through freed button lines

- The CYD's headers give two outputs (22, 27) and one input (35), and GPIO21 is the backlight. The link takes all
  three: SCK = 22, MOSI = 27, MISO = 35 (via a 10k/20k divider). There's no RESET line from the CYD until phase 5.
- The X9Cs are stepped by the ATmega16 on PD2 (U/D), PD3 (INC amplitude) and PD4 (INC offset), wired through the START,
  RIGHT and UP button footprints. The lines are driven open-drain and idle low, so pressing a button can't short a pin
  and does nothing at rest.
- The CYD still owns pot positions and the ±5 V safety rules; the AVR just executes POT_STEP.
- No level buffer for now (owner's call); the link soak test decides. Design: `docs/superpowers/specs/2026-12-17-phase1-2-design.md`.
