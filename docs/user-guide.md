# CYD-DDS user guide

CYD-DDS is a function generator, 0.01 Hz to 250 kHz, built from the "AVR DDS signal generator V2.0" kit with an
ESP32 touchscreen board (CYD) as its front panel. You can control it three ways: the touchscreen, a web page
(coming in the next phase), or SCPI commands from a computer (see [scpi.md](scpi.md)).

> **Levels are nominal for now.** The amplitude and offset come from the circuit's design values until the
> digital pots are fitted and calibrated. Expect them to be off by 10% or more. The screen shows a `NOMINAL` badge
> until then.

## First start

On its first start, the screen asks for **touch calibration**. Touch the centre of each of the three targets with
a stylus or a fingernail. If the points don't make sense (for example, two taps in the same place), it asks again.
You can calibrate again at any time from Settings → Touch. If touches land in the wrong place so badly that you
can't reach Settings, **hold a finger on the screen while you power the CYD on**. That starts calibration.

![Calibration](img/touch-calibration.png)

## Home screen

![Home](img/touch-home.png)

| Area | What it does |
|---|---|
| `CYD DDS`, dot, badges | **Wi-Fi dot:** blue when connected, amber when the setup hotspot is on, red when off. **`AVR` badge:** red when the waveform chip isn't answering. **`NOMINAL`:** the levels aren't calibrated. |
| ⟲ ☰ ⚙ | Sweep, Presets and Settings. |
| FREQUENCY | Tap to type a frequency. A `SWEEP` badge appears while a sweep runs. |
| Waveform row | Sine, square, triangle, rising ramp, falling ramp, ECG, noise, and `USR` (a user wave loaded over SCPI). |
| AMPLITUDE / OFFSET | Tap to type a value. |
| OUTPUT | Turns the output on and off. With the output off, the output sits at the offset voltage. `SYNC on` or `HS on` shows when one of those is active. |

If the generator can't make a change, a red message appears at the bottom and nothing changes. For example, "Out
of range (limit +/-5 V peak)", or "AVR not answering" when the waveform chip doesn't reply.

## Typing a value

![Keypad](img/touch-keypad.png)

1. Type digits and the decimal point. **⌫** deletes the last character. **+/-** sets the sign, for the offset
   only.
2. Finish with a unit key, or with **OK**:
   - for frequency, **kHz** or **Hz**;
   - for levels, **V** or **mV**;
   - **OK** uses the unit shown in the entry box.
3. A value outside the allowed range is refused, the range is shown, and the keypad stays open. **✕** closes the
   keypad without changing anything.

![Out of range](img/touch-keypad-range.png)

Ranges:

| Setting | Range |
|---|---|
| Frequency | 0.01 Hz – 250 kHz |
| Amplitude | 0 – 10 Vpp |
| Offset | −5 V to +5 V |

The output must stay within ±5 V, so `|offset| + amplitude/2 ≤ 5 V`. The offset range also shrinks as the
amplitude goes down, because the offset is applied before the gain stage: at 1 Vpp it is about ±0.5 V. To raise
both, lower one first: set the offset to 0, then the amplitude, then the offset.

## Sweep

![Sweep](img/touch-sweep.png)

Set START, STOP and TIME (tap each one), choose LIN or LOG spacing, then tap SWEEP to start or stop it.

- The sweep repeats, stepping up to 50 times a second.
- While it runs, typing a frequency on the home screen only stores the frequency. When the sweep stops, the
  output returns to it.

## Presets

![Presets](img/touch-presets.png)

There are ten slots, 0–9. **Tap** a slot to recall it. **Hold** a slot to save the current settings in it,
including the user wave. Each slot shows its frequency, waveform and amplitude. Presets are shared with SCPI's
`*SAV` and `*RCL`.

## Settings

![Settings](img/touch-settings.png)

| Row | |
|---|---|
| WI-FI | The connection and address. **Hotspot** starts the setup hotspot now (see below). |
| THEME | Tap to step through Bench, Studio, Synthwave, Paper, Phosphor, Dark and Amber, the themes of OpenOWON. The web page will use the same setting. |
| BRIGHTNESS | Backlight, 10–100%. |
| TOUCH | Runs touch calibration again. |
| VERSIONS | Firmware versions of the CYD and the waveform chip. |
| UPDATES | Firmware updates from GitHub, coming in phase 5b. |

| Paper | Synthwave |
|---|---|
| ![Paper](img/touch-theme-paper.png) | ![Synthwave](img/touch-theme-synth.png) |

## Wi-Fi setup

With no network saved, the CYD opens a hotspot named `CYD-DDS-xxxx`.

1. Join that hotspot from a phone and open `http://192.168.4.1`.
2. Choose your network, enter its password, and tap **Save and connect**.
3. Once it's connected, the CYD's address is shown in Settings. Use `cyd-dds.local` from a computer.

Over USB, you can do the same thing with the SCPI command `SYST:COMM:LAN:SSID "network","password"`.

If the saved network can't be reached for 30 seconds, the hotspot comes back. It closes again 10 seconds after
the CYD connects.

## Controlling it from a computer

USB serial (115200 baud) or TCP port 5025 on `cyd-dds.local` accept SCPI commands:

```sh
printf 'FREQ 1kHz;FUNC SIN;VOLT 2;OUTP ON;*OPC?\n' | nc cyd-dds.local 5025
```

The touchscreen updates immediately when settings are changed this way. The full command list is in
[scpi.md](scpi.md).
