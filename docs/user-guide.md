# CYD-DDS user guide

CYD-DDS is a function generator, 0.01 Hz to 250 kHz, built from the "AVR DDS signal generator V2.0" kit with an
ESP32 touchscreen board (CYD) as its front panel. You can control it three ways: the touchscreen, a web page, or
SCPI commands from a computer (see [scpi.md](scpi.md)). All three stay in step: a change made in one shows in the
others at once.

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
| THEME | Tap to step through Bench, Studio, Synthwave, Paper, Phosphor, Dark and Amber, the themes of OpenOWON. The web page follows the same setting. |
| BRIGHTNESS | Backlight, 10–100%. |
| TOUCH | Runs touch calibration again. |
| VERSIONS | Firmware versions of the CYD and the waveform chip. |
| UPDATES | **Check now**, then **Install** when a newer release is found. See [Updates](#updates). |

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

## Web page

Once the CYD is on your network, open **http://cyd-dds.local** (or the address shown in Settings). On the setup
hotspot, before a network is saved, the same address shows the Wi-Fi setup page instead.

The page has the same themes as the touchscreen, and they are one setting: choosing a theme on the page changes
the touchscreen too.

| Part | What it does |
|---|---|
| Top bar | The connection dot (red while reconnecting), the `NOMINAL` tag, the theme picker and ⚙ for settings. A banner under it explains a lost connection, or a waveform chip that isn't answering. |
| Output | **Waveforms:** the waveform buttons. **Values:** click the frequency, amplitude or offset to type a new value, with or without a unit (`1.5k`, `440`, `250 kHz`, `500m`, `-1.2`), then press Enter. A refused value shows why, in red, and the field stays open. **Buttons:** OUTPUT, SYNC and the HS square output (click its frequency to change it). |
| Waveform | **Preview:** the table the generator is playing. **Draw:** sketch a user wave with the mouse or a finger. **Load CSV…:** load 256 values (0–255, separated by commas, spaces or new lines). Check the preview, then **Send as user wave**. A file with the wrong count or a bad value is refused, with the reason, before anything is sent. |
| Sweep | Click start, stop or time to change them. Choose LIN or LOG, and turn the sweep on or off. |
| Presets | Click a slot to recall it. **Save** stores the current settings in that slot. |
| ⚙ Settings | **Wi-Fi:** status, the address, and "Change network". **Page password:** see below. **Display:** touchscreen brightness. **Firmware:** the versions. **Calibration:** the level state. **SCPI console:** type any command and see the reply. |

### Page password

By default, anyone on your network can use the page. To require a password, set one under ⚙ → Page password, or
with `SYST:COMM:LAN:WPAS "secret"` over USB. Browsers then ask for it, with the user name `cyd`.

- The password also protects the Wi-Fi setup page.
- Clear it the same way, with an empty password.
- TCP port 5025 and USB stay open either way.
- If you forget the password, clear it over USB.

## Updates

The CYD looks for a newer release only when you ask: Settings → UPDATES → **Check now** on the touchscreen, or
⚙ → Updates → **Check now** on the web page. It needs the CYD on a network with internet access (the setup
hotspot has none).

- **A newer CYD release:** the button becomes **Install**. The CYD downloads the image into its spare slot,
  checks its size and SHA-256, and restarts into it. The touchscreen shows the progress and ignores touches
  meanwhile; don't unplug it.
- **The new image checks itself.** It must bring up the waveform chip link, the touchscreen and the web page
  within 60 seconds. If it doesn't, the CYD restarts into the version it had before, by itself.
- **A newer waveform chip (AVR) release:** the button becomes **Install AVR**. It takes about ten seconds,
  then the CYD restarts; the output is off afterwards. This needs the AVR bootloader, which is installed once with the USBasp
  ([install.md](install.md)); without it, the CYD says so and changes nothing.
- **If an AVR update is cut off** (power lost, cable pulled), the waveform chip waits in its bootloader, and the
  next **Install AVR** finishes the job.

Developers can point the check at their own manifest (`SYST:UPD:URL`) and install over USB (see
[developer-guide.md](developer-guide.md#updates-and-releases)).

## Controlling it from a computer

USB serial (115200 baud) or TCP port 5025 on `cyd-dds.local` accept SCPI commands:

```sh
printf 'FREQ 1kHz;FUNC SIN;VOLT 2;OUTP ON;*OPC?\n' | nc cyd-dds.local 5025
```

The touchscreen updates immediately when settings are changed this way. The full command list is in
[scpi.md](scpi.md).
