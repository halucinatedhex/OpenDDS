# Phase 1 bring-up: link, firmware and harness (2026-12-17)

Branch `phase1-link-and-harness`. Plan: `docs/superpowers/plans/2026-12-17-phase1-link-and-harness.md`.
Run data is in `bench/runs/<run>/` (gitignored); the numbers below are copied from those reports.

## Flashing

| Board | What | Result |
|---|---|---|
| ATmega16 | `make -C avr-firmware flash fuses CONFIRM=erase-stock` (owner approved) | 4194 bytes written and verified. Fuses read back lfuse 0x3F, hfuse 0xC9; lock 0xFF. Stock firmware erased (it was read-locked; no copy exists). LCD: `CYD-DDS v0.1` / `waiting for CYD` |
| CYD | `pio run -e cyd -t upload` | Hash verified. Screen: `CYD-DDS 0.1`, link state. The previous firmware is in `hw/backup/cyd/` |

The first fuse read failed with "target does not answer" until the owner reseated the USBasp. avrdude's
"cannot set sck period" warning is the old USBasp firmware ignoring `-B`; harmless.

## Wiring as built

JP10-7 SCK → GPIO22 (10 kΩ to GND), JP10-1 MOSI → GPIO27, JP10-9 MISO → 10 kΩ → GPIO35 (20 kΩ to GND),
JP10-4 GND → CYD GND. JP10-2 (5 V) and JP10-5 (RESET) unconnected. CYD on USB (it enumerated as
`/dev/cu.usbserial-210`, later `-8320` after a replug; the scripts pick the first `/dev/cu.usbserial-*`).

Probes: CH1 (10×) on the DAC node via a wire soldered by the owner. R18's free end is **not** the DAC node
(no response to DAC code). CH2 (1×, BNC cable) on the HS BNC.

## Link checks

- `PING` → `OK DDS proto=1 fw=0.1`. 200 pings in 2.0 s (about 10 ms per USB round trip), 0 retries.
- The AVR's link-error counter read 2432 at first contact and did not move afterwards. Those errors built up
  while the cable was off: PB7 (SCK) floats with nothing attached, because the pull-down is on the CYD side.
  Harmless when the CYD is connected; a reset of either board while connected adds none.

## DAC node and capture conversion

| DAC code | DAC node |
|---|---|
| 0 | −0.48 V |
| 128 | 1.88 V |
| 255 | 4.28 V |

18.7 mV per step. The node goes slightly negative at code 0 because, with the pots out, the open-loop op-amp
pulls it through the 100 kΩ resistor. 1 kHz sine: 1000 Hz, 4.84 Vpp. HS at 1 kHz: 1000 Hz, 0 to 5.2 V.

The capture conversion `volts = ((255 − raw) − 130 − offset/vdiv·25) / 25 · vdiv` matches the scope's own
VAV/VMAX within one count (0.02–0.12 V), at offset 0 (CH2) and at −1.9 V (CH1).

## Soak (run `soak1`): PASS

10 000 cycles of PING, SET_INC (random), RUN, STATUS with the increment read back, plus an abort test every
500 cycles (a frame cut off after 3 bytes, then PING and STATUS: running unchanged, AVR error count +1).

**0 failures, 0 retried attempts in 40 060 transactions, 20 of 20 abort tests passed**, 494 s.
The 74AHCT125 buffer is not needed.

## Frequency accuracy (run `freq2`)

40 log-spaced points from 1 Hz to 250 kHz, sine on CH1 and HS on CH2: all 80 points measured.

- Every point within ±2 %, most within ±0.5 %. Medians: sine −1147 ppm, HS −739 ppm.
- The scatter is the scope's, not the DDS's. The DS1052E reports 3 significant digits and works out the period
  from the 2–5 periods on screen (about 250 samples per period, so about 0.4 % resolution). Two separate
  sources show it: the DDS sine at 69 870 Hz and the Timer1 HS output at 70 175 Hz both read 69 400 Hz.
- **The crystal's ppm offset cannot be resolved with this scope.** Its front-panel counter is not readable over
  USB (`:COUN:VAL?` gets no answer). A real figure needs a frequency counter, or the CYD timing the HS output
  against its own crystal (a later phase).

## Waveform shape (run `shape3`): PASS

Each wave at 100 Hz and 10 kHz, DDS in sync mode with the scope triggered on the sync pulse (CH2), 16-sweep
average, compared with its table after fitting phase, gain and offset. RMS difference as % of full swing:

| Wave | 100 Hz | 10 kHz |
|---|---|---|
| sine | **0.63** (target < 2) | 0.70 |
| triangle | 0.65 | 0.68 |
| sawtooth | 0.53 | 3.14 |
| reverse sawtooth | 0.57 | 3.05 |
| ECG | 2.03 | 2.10 |
| square | 5.92 | 5.24 |

The square and the 10 kHz sawtooths score high because of their jumps: a sample that lands mid-edge counts as a
full-scale error, and at 10 kHz the edge spans several 0.4 µs samples. Nothing here suggests a DAC fault; the
2nd harmonic on the sine is 0.56 % and the 3rd 0.11 %.

The sync loop and its PD5 sync pulse were exercised here for the first time; both work.

## Scope quirks found (DS1052E, firmware 00.02.06.00.01)

These cost two invalid runs each; all are handled in `bench/rigol.py` and covered by tests.

1. **Exponent arguments are silently ignored.** `:TIM:SCAL 5e-06` leaves the timebase unchanged, while
   `0.000005` works. Python's `%g` switches to exponents below 1e-4, so all timebases under 100 µs/div were
   lost (run `freq1`, discarded). Numbers are now sent as plain decimals.
2. **The first ~45 waveform points are wrong.** Shape errors fall from ~2.4 % to ~0.6 % once they are dropped and
   stay flat after about 45. `capture()` drops 50.
3. **The waveform block is short.** The header says `#800000600`, but 600 bytes arrive in total, so 590 points.
   Spacing is still 12·tdiv/600 (checked: 250 points per 1 ms period at 0.2 ms/div).
4. **Averaging keeps old sweeps** across a signal change unless restarted: the first capture of `shape1` was a
   blend of the new sine and the previous flat level. `setup()` now switches to NORM and back.
5. **Waves with several level crossings per period** (ECG) trigger on different features from sweep to sweep,
   smearing the average. The shape test triggers on the DDS sync pulse instead.

## Firmware changes made during bring-up

- CYD: test-only `LINKABORT` command, used by the soak's abort test.
- No AVR firmware changes were needed.

## Open items for phase 2

- Fit the X9C503s with the 47 kΩ offset series resistor. First check CS-tied-low stepping and the factory wiper
  positions with a meter.
- Record which pad the DAC-node wire is soldered to.
- Optional: an accurate crystal-offset measurement (counter, or the CYD timing HS).
