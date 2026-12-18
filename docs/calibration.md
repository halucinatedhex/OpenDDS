# Calibration (phase 2, not done yet)

Until the X9C503 digital pots are fitted and calibrated, amplitude and offset follow the circuit's design values,
and everything says so: `CAL:STAT?` answers `NOMINAL`, and the touchscreen and the web page show a `NOMINAL` tag.
Frequency doesn't need calibrating: it comes from the 16 MHz crystal (phase 1 measured it on the scope).

What phase 2 will add, once the pots are in:

- **Fitting:** the amplitude pot replaces the board's gain potentiometer and the offset pot the offset one; the
  AVR drives them through the old button lines (`DIAG:POT`, `DIAG:POTHOME`). The wiring goes in the phase 2
  bring-up notes.
- **Measuring:** a bench script steps each pot through its 100 taps and reads the output on the Rigol, giving a
  table of gain per amplitude tap and volts per offset tap.
- **Storing:** the tables go in the CYD's flash, and `CAL:STAT?` becomes `CALIBRATED`. The level model then uses
  the measured tables instead of the design values, with the same ±5 V rule (scpi.md).
