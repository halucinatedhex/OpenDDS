# Kickoff brief: CYD front end for the ATmega16 DDS signal generator

Paste this as the first message of the new Claude Code session. Run that session on the
bench computer that the scope and the CYD plug into, so it can drive both.

---

## Goal

Turn a cheap ATmega16 "AVR DDS signal generator V2.0" kit into a proper instrument:

- An ESP32 "Cheap Yellow Display" (CYD) replaces the buttons and the 1602 LCD as the user interface.
- Digital pots replace the two analog pots (amplitude and DC offset).
- SCPI control over USB and over the network (raw socket, port 5025).
- A touch UI on the CYD.
- A web UI for phone or computer, modelled on my <Open O1 — add link> project, with firmware updates published from a GitHub repo.
- An automated test suite that uses my Rigol scope to calibrate amplitude and offset and to report accuracy.

The hardware rules:
- **Change the DDS board as little as possible.** Plug-and-play is the ideal.
- **Rewriting software is fine**, including reflashing the ATmega16.
- **The CYD has very few free pins**, so spend them carefully.

## Decisions already made

- **The CYD is the brain.** It owns all state, the SCPI parser, the calibration tables (in its flash storage) and the UIs. The ATmega16 becomes a minimal waveform engine that takes a small binary protocol: set the phase increment, select or load a wave table, run/stop, raw HS settings, and raw pot codes. Strip the menus out of the fork. The AVR firmware should rarely need to change.
- **Scope:** Rigol DS1052E / DS1102E, USB-TMC only (no LAN). Use pyvisa with pyvisa-py and pyusb, or the Linux `usbtmc` driver. These scopes are known to be slow and flaky over USB, so build in delays between commands, retries and sanity checks on every reading.
- **Bench host:** my desktop/laptop, so tests run only while it is on. Make the harness resumable (checkpoint after each point) so a long run can be stopped and continued.
- **Whether the CYD replaces the LCD:** decided after the board survey.

## Board survey from photos (still to be checked with a meter)

- **MCU:** ATmega16A-AU, a surface-mount TQFP-44 package soldered to the board. It is not socketed, so a DIP interposer is not possible. Some TQFP-44 pin numbers: PB5 MOSI = 1, PB6 MISO = 2, PB7 SCK = 3, RESET = 4, PD0 = 9, PD1 = 10, PD2 = 11.
- **JP10:** an unpopulated 2×5 footprint, almost certainly the standard 10-pin AVR ISP header. Confirm with continuity to pins 1–4 above.
- **Power:** an AMS1117-5.0 makes +5 V from the DC jack, and U5 is a 7660 charge pump, presumably making about −5 V. So the analog stage probably runs on ±5 V and the pots may see negative voltages.
- **R-2R ladder:** R1–R17 are 10 kΩ (1002) and 20 kΩ (2002), so the DAC has a 10 kΩ output impedance.
- **Op-amp:** the top 8-pin chip near the BNCs; its marking is unclear in the photo. With R18–R21 around it.
- **LCD:** soldered into the board, not socketed. Replacing it with the CYD means desoldering it.
- **Pots:** amplitude R23 = 50 kΩ, offset R24 = 1 kΩ.

### Proposed link after the survey: SPI through the JP10 ISP header
- **The cable:** fit a 2×5 header in JP10. That is the only change to the DDS board. One ribbon to the CYD carries 5 V, GND, SCK, MOSI, MISO and RESET.
- **CYD side:** its microSD slot bus (GPIO 18 SCK, 23 MOSI, 19 MISO, 5 → AVR RESET). Put a level shifter or divider on MISO, because the AVR drives it at 5 V. A USBasp uses the same header during development.
- **Uses:**
  - Programming: the CYD can reflash the ATmega16 itself.
  - Commands: the ATmega16 runs as an SPI slave. Its transfer-complete interrupt sets the output loop's stop flag. Move that flag off SPCR.CPHA, because SPCR is now in use; pick another bit that `sbis` can test.
- **The LCD stays** as a status display.

### Proposed pots after the survey: the X9C family, driven by the CYD
- **Why X9C:** its pot pins tolerate −5 V to +5 V, which matches the likely ±5 V analog rails. Its logic inputs accept 3.3 V.
- **Parts:**
  - Amplitude: an X9C503 (50 kΩ, matching the original).
  - Offset: an X9C103 (10 kΩ) instead of 1 kΩ. That keeps the current across ±5 V near 1 mA; check the X9C102's ratings before considering it. The CYD calibration table absorbs the curve that the higher value causes.
- **Wiring:** 4 CYD pins, with up/down and step shared and one chip select per pot: GPIO 22 and 27 (CN1) plus two of the RGB LED pins (4, 16, 17).
- **Measured (pots removed, unloaded):** offset pads 0 V and 4 V; amplitude pads −3 V to +4 V. The amplitude pot sees negative voltage, which rules out single-supply parts such as the MCP41xxx and TPL0501 for it. The X9C's −5 V to +5 V range fits both pots, with about 1–2 V of margin. Recheck the voltages with the digital pots fitted, since unloaded readings can shift.

## What is known about the board

The pinout comes from the source of the improved open-source firmware for this design,
https://github.com/dev26th/avr_dds_20 (`main.c`). **Check it against my board; clones differ.**

| Function | ATmega16 |
|---|---|
| R-2R DAC (8-bit) | PORTA |
| LCD 1602, 4-bit (RS, RW, E, D4–D7) | PORTC (PC0, PC1, PC2, PC4–PC7) |
| Buttons DOWN / LEFT / START / RIGHT / UP | PD0 / PD1 / PD2 / PD3 / PD4 (DOWN and LEFT share the serial RXD/TXD pins) |
| High-speed square output | PD5 |
| Crystal | 16 MHz |

- **How the output loop stops:** the waveform comes from a cycle-counted assembly loop that writes PORTA. On each pass it checks one bit (`sbis SPCR, CPHA`) and exits when that bit is set. The button interrupts (INT0, INT1, INT2) set it. Any new command path has to stop the loop the same way. If the SPI port gets used for the link, that flag has to move to another I/O register bit that `sbis` can test (I/O addresses 0x00–0x1F).
- **Frequency range:** the fork reaches about 250 kHz on the R-2R output.
- **Pot values (read from the markings):** amplitude 503 = 50 kΩ, offset 102 = 1 kΩ. Still to trace: where each pot's three pins connect (supply rails, signal, op-amp input or feedback), which decides the digital-pot choice.
- **Output stage:** an LM358 with two pots. One sets the amplitude and carries the signal itself. The other sets the DC offset.

## Phases

The bench work is in phase 0 and phase 1 only. Keep both as short and simple as possible. Get automation running as early as possible, so most later work happens without me there.

### Phase 0 — Board survey (one short bench visit)
- **Pictures:** photograph both sides of the board.
- **Is the ATmega16 socketed?** If it is, a DIP-40 interposer becomes an option. Also check whether the LCD plugs into a header or is soldered.
- **Is there an ISP header?** That is the 6- or 10-pin connector carrying MOSI, MISO, SCK and RESET.
- **Trace the pot circuit.** Find the LM358's supply voltage and measure the signal and DC voltages on each pot terminal, so digital-pot parts can be chosen against their voltage limits.
- **Back up the chip.** Read and save the fuses and the stock flash with avrdude before writing anything.

### Phase 1 — Link proof of concept (needs the bench)
Pick the CYD↔ATmega link from what phase 0 finds. Ranked candidates:
1. **ISP header (if present).** One cable carries power, SPI and reset. The CYD could then also reflash the ATmega16 as an ISP programmer, which makes over-the-air updates of both chips possible.
2. **The LCD's 16-pin header, with the CYD replacing the LCD.** The header carries 5 V, GND and seven PORTC lines. PORTC has no pin-change interrupts on the ATmega16, so this also needs one wire to a button interrupt line, START (PD2, INT0), to stop the output loop.
3. **Serial on the DOWN button pad (PD0/RXD).** Wire CYD GPIO27 through 1 kΩ to the pad. The pin's pull-up idles high, as a serial line does. The receive interrupt sets the stop flag. While remote mode is on, the firmware disables the PD0 pull-up and ignores the DOWN button. For replies, an optional resistor divider goes from PD1 to CYD GPIO22.

Deliverables:
- **ATmega16 firmware:** a fork of avr_dds_20 with a remote-command mode.
- **CYD firmware, first version:** a transparent bridge from the USB serial port to the ATmega16. The PC can then send commands from day one, and the test harness can start before any interface exists.

### Phase 2 — Digital pots and calibration
- **Who writes the pot codes:** the CYD calculates every code. Either the CYD drives the pot over SPI itself, or it sends raw codes to the ATmega16, which bit-bangs them on spare pins (PB0, PB1, PB3, PB4, PD6, PD7). The second option keeps a single cable between the CYD and the board. If the chip is socketed, a DIP-40 interposer board under it can reach any pin without soldering on the DDS board.
- **Choose the parts:** a dual digital pot (for example MCP4231, MCP42010, or a dual-supply part if the signal swings below 0 V). Decide whether the CYD or the ATmega16 drives it. The CYD's microSD slot exposes an unused SPI bus (GPIO 5/18/19/23), and an SD-slot breakout would avoid soldering on the CYD.
- **Check the pot's bandwidth** at the top output frequency.
- **Calibration harness** (Python, pyvisa): step through the pot codes, take Vpp, Vmax, Vmin, Vavg and frequency readings from the scope, fit and store lookup tables (in the CYD's flash storage or the ATmega's EEPROM), then check accuracy at random settings and write a report.
- **Know the limits:** the scope has 8-bit vertical resolution and roughly ±3% DC gain accuracy, so it caps achievable accuracy. Use averaging, the best volts/div setting for each reading, and a DMM cross-check for offset if one is available.

### Phase 3 — Define and implement the SCPI command set
- **Standard commands:** IEEE 488.2 commands such as `*IDN?`, `*RST` and `*OPC?`, plus a `SOURce`-style subsystem modelled on common function generators: function, frequency, amplitude, offset, output on/off, sweep, burst/pulse, HS output.
- **Errors:** a `SYSTem:ERRor?` queue.
- **Transports:**
  - USB: the CYD's USB port is a USB-serial chip, so this is SCPI over a serial port, not USBTMC.
  - Network: a raw socket on port 5025 over Wi-Fi, which also answers telnet.
- **Shared code:** one parser serves both transports and the UIs, and the command set is documented in `docs/scpi.md`.
- **Testing:** the phase 2 harness becomes the regression suite.

### Phase 4 — CYD touch UI
LVGL screens for frequency entry, waveform, amplitude, offset, sweep and presets, built on the SCPI layer.

### Phase 5 — Web UI and firmware updates
- **Web UI:** a page served from the CYD, modelled on <Open O1>, that works on phone and desktop.
- **CI:** GitHub Actions builds both firmwares and publishes releases.
- **Updates:** the CYD updates itself over the air from those releases, and reflashes the ATmega16 too if the ISP link exists.

## Suggested repo layout

```
avr-firmware/    ATmega16 fork (avr-gcc, Makefile)
cyd-firmware/    PlatformIO, ESP32 (bridge → SCPI → LVGL UI → web UI)
hw/              wiring notes, photos, digital-pot breakout
bench/           Python: pyvisa scope driver, calibration, accuracy reports
docs/            scpi.md, calibration method, design decisions
```

## Open questions for me

1. Do I have a DMM with a remote interface, for cross-checking the offset?
2. Which operating system is the bench computer running? (It decides the USB-TMC driver setup.)
3. Which CYD variant do I have (for example ESP32-2432S028R)?
4. Which AVR programmer do I have (for example a USBasp)?
5. What is the link to the Open O1 project, to use as the model for the web UI?

Start with brainstorming the design and the phase 0 checklist. Don't write firmware until the board survey is done.
