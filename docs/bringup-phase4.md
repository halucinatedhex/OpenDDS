# Phase 4 bring-up: touch UI (2026-12-18)

Branch `phase4-touch-ui`, built on `phase3-scpi`. Plan: `docs/superpowers/plans/2026-12-18-phase4-touch-ui.md`.
User guide: `docs/user-guide.md`.

## Results

These were checked overnight, with nobody at the bench and the AVR board unpowered.

| Check | Result |
|---|---|
| Host tests | CYD `lib/*`: 57/57. Bench: 54/54. |
| `bench/ui_check.py --run ui2` (injected taps, screenshots) | **7/7 PASS** |
| … keypad `2`,`5`,`kHz` | Shows "AVR not answering". `FREQ?` stays 1000 (the right path with the AVR off). |
| … keypad 300 kHz | Refused with "Range 0.01 Hz - 250 kHz". `FREQ?` is unchanged. |
| … tap SQU | Red toast. `FUNC?` stays SIN. |
| … SCPI to UI | `SWE:STAR/STOP/TIME/SPAC` set over SCPI show on the sweep page. |
| … preset | Holding slot 3 saves it, and the slot shows its summary. |
| … theme with the keypad open | `DISP:THEM PAPER` closes the keypad and redraws cleanly. Synthwave, Phosphor and Amber also checked. |
| … heap after every screen | 118 908 bytes free, largest block 55 284. |
| Build | Flash 1.46 MB of 1.875 MB (74%). Static RAM 66 KB. |

The screenshots in `docs/img/` come from the device itself (`DIAG:SCREEN?`).

## Still to check by hand

- **Touch with a finger.** Run the first-boot calibration, then tap around. Overnight, touches were injected in
  screen coordinates, so the XPT2046 reading and the calibration fit were only host-tested. The stored
  calibration was cleared afterwards, so the calibration screen shows at the next start.
- **With the AVR powered:** run `bench/ui_check.py --run ui3`. keypad-freq should then read 25000, and wave-tap
  SQU.
- **Brightness slider** feel, and how readable each theme is on the real panel.

## Decisions taken during the build

- **LVGL allocates from the ESP heap**, not a fixed pool: a 48 KB pool ran out. The largest free block (55 KB) is
  the number to watch when TLS arrives in 5b.
- **LVGL errors are printed** on the serial port.
- **Amplitude and offset use the keypad only** (no slider).
- **The theme button steps through the themes** in turn.
- **Rebuilds happen outside LVGL callbacks**, and the keypad is deleted asynchronously.
- **Translucent OpenOWON colours** (the Synthwave card and line, the Phosphor line) are mixed down to solid
  colours.
