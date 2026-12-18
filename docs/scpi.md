# CYD-DDS SCPI reference

CYD-DDS accepts SCPI commands over USB serial and over the network. Every transport reaches the same instrument
and shares one error queue.

## Connecting

| Transport | Details |
|---|---|
| USB serial | 115200 baud, 8N1. End each line with LF (CR LF also works). Opening the port restarts the CYD; wait about 4 s. |
| TCP | Port 5025, raw socket, up to 2 clients at once. Telnet works too: its option bytes are ignored. |
| Name | `cyd-dds.local` (mDNS), service `_scpi-raw._tcp`. `SYST:COMM:LAN:IP?` returns the address, which is also on the screen. |

```sh
printf '*IDN?\n' | nc cyd-dds.local 5025
```

```python
import socket
s = socket.create_connection(("cyd-dds.local", 5025))
s.sendall(b"FREQ 1kHz;FUNC SIN;VOLT 2;OUTP ON;*OPC?\n")
print(s.makefile().readline())   # "1"
```

The bench client `bench/dds.py` wraps the USB transport: `DDS(port).scpi("FREQ?")`. It raises an exception if
the command fails.

## Syntax

- **Headers** are case-insensitive. Each keyword can be written long or short: `FREQuency` accepts `FREQ` or
  `FREQUENCY`. A keyword in brackets is optional, so `[SOURce:]FREQuency` is also `SOUR:FREQ`.
- **Queries** end in `?`.
- **Several commands on one line** are separated by `;`. Each one starts from the root, and a leading `:` is
  allowed. The answers to all the queries on a line come back on one line, joined by `;`. A line with no query
  gets no answer.
- **When a command fails**, its error is queued and the rest of the line is skipped. Read errors with `SYST:ERR?`.
- **Numbers** accept a decimal point and an exponent (`1.5e3`), and these units: `HZ`, `KHZ`, `MHZ`, `V`, `MV`,
  `S`, `MS`. `MIN` and `MAX` are accepted wherever a range is given below.
- **Booleans** are `ON`, `OFF`, `1` or `0`.
- **Strings** go in `"..."` or `'...'`. A definite-length block looks like `#3256<256 raw bytes>`.
- **Line length** is at most 2048 bytes, not counting the bytes inside a block.

## Commands

| Command | Range | Query returns | Notes |
|---|---|---|---|
| `*IDN?` | | `CYD-DDS,DDS-1,<MAC>,<CYD version>/<AVR version>` | The AVR version is `?` if the ATmega16 does not answer. |
| `*RST` | | | Defaults: 1 kHz sine, 1 Vpp, offset 0, output off, sync, HS and sweep off. |
| `*CLS` | | | Clears the error queue. |
| `*OPC?` | | `1` | Commands finish before their line is answered, so this only confirms the earlier commands are done. |
| `*SAV n` / `*RCL n` | 0–9 | | Saves or restores the whole state, including the user wave. Stored in flash. `*RCL` of an empty slot gives -224. |
| `SYST:ERR?` | | `<code>,"<text>"` | Oldest error first. Returns `0,"No error"` when the queue is empty. |
| `SYST:VERS?` | | `1999.0` | |
| `OUTPut[:STATe]` | bool | `1`/`0` | With the output off, the output sits at the offset voltage. |
| `OUTPut:SYNC` | bool | `1`/`0` | Sync pulse on PD5. The top frequency drops to about 2/3 of normal. Turns HS off. |
| `[SOURce:]FREQuency` | 0.01 Hz – 250 kHz | `%.10g` Hz | Resolution is 16 MHz/(10·2³²), about 0.37 mHz (0.25 mHz with sync). |
| `[SOURce:]FUNCtion` | `SINusoid`, `SQUare`, `TRIangle`, `RAMP`, `NRAMp`, `ECG`, `NOISe`, `USER` | the short form, e.g. `SIN` | `NRAMp` is a falling ramp. `USER` plays the table loaded with `DATA:USER`. |
| `[SOURce:]DATA:USER` | 256 values 0–255, as CSV or a `#3256` block | the 256 values as CSV | 128 is mid-scale. If USER is the active wave, the new table plays at once. |
| `[SOURce:]VOLTage` | 0–10 Vpp | Vpp | Nominal until calibration (see below). |
| `[SOURce:]VOLTage:OFFSet` | ±5 V | V | |
| `HS:FREQuency` | 0.12 Hz – 8 MHz | Hz | High-speed square wave from Timer1 on PD5. The frequency steps are 16 MHz/(2·N·k). |
| `HS:STATe` | bool | `1`/`0` | Turns sync off: HS and sync share PD5. |
| `[SOURce:]SWEep:STARt` / `:STOP` | 0.01 Hz – 250 kHz | Hz | |
| `[SOURce:]SWEep:TIME` | 0.05–3600 s | s | One sweep, which then repeats. |
| `[SOURce:]SWEep:SPACing` | `LINear`, `LOGarithmic` | `LIN`/`LOG` | |
| `[SOURce:]SWEep:STATe` | bool | `1`/`0` | Steps up to 50 times a second. Each step leaves a flat spot of about 1 ms. While a sweep runs, `FREQ` only stores the frequency, and turning the sweep off returns to it. |
| `MEMory:STATe:VALid? n` | 0–9 | `1`/`0` | Whether preset slot n holds settings. |
| `MEMory:STATe:SUMMary? n` | 0–9 | `<freq>,<wave>,<vpp>,<offset>`, or `""` if empty | A summary of slot n, for listing the presets. |
| `CALibration:STATe?` | | `NOMINAL` | Becomes `CALIBRATED` in phase 2. |
| `DISPlay:THEMe` | `BENCH`, `STUDIO`, `SYNTH`, `PAPER`, `PHOSPHOR`, `DARK`, `AMBER` | the name | The touchscreen theme. Stored. The touch UI redraws in the new theme. |
| `DISPlay:BRIGhtness` | 10–100 (whole numbers) | percent | Backlight. Stored. |
| `SYSTem:COMMunicate:LAN:SSID "<ssid>","<password>"` | | | Saves the Wi-Fi network and joins it. Over USB this is the way to set up Wi-Fi without the setup hotspot. |
| `SYSTem:COMMunicate:LAN:WPASsword "<password>"` | up to 63 characters; `""` clears it | `1`/`0` (whether one is set; never the password) | The web page password (user `cyd`). Stored. TCP and USB are not affected. |
| `SYSTem:COMMunicate:LAN:IP?` / `:HOSTname?` / `:STATus?` | | address / `cyd-dds.local` / `CONNECTED <ssid>`, `CONNECTING <ssid>`, `AP <hotspot>` or `OFF` | |

### Updates

| Command | Range | Query returns | Notes |
|---|---|---|---|
| `SYSTem:UPDate:CHECk` | | | Fetches the release manifest. The check runs from the main loop; poll `SYST:UPD:STAT?`. |
| `SYSTem:UPDate:STATe?` | | `"<phase>","<words>"` | Phase is `IDLE`, `CHECKING`, `UPTODATE`, `AVAILABLE`, `INSTALLING`, `FAILED` or `DONE`. The words are what the touchscreen shows. |
| `SYSTem:UPDate:LATest?` | | `"<version>","<AVR version>",<CYD newer 0\|1>,<AVR newer 0\|1>` | From the last successful check; empty strings before one. |
| `SYSTem:UPDate:INSTall` | `CYD`, `AVR` | | Installs from the last check. -221 if that part has no newer version, or something else is busy. The CYD restarts into its new image. |
| `SYSTem:UPDate:URL "<url>"` | `http://` or `https://`, or `""` | the URL | A developer manifest URL instead of the GitHub release. Stored. `""` returns to the default. |
| `SYSTem:UPDate:LOCal:BEGin <size>,"<sha256>"[,CYD\|AVR]` | CYD: up to 1966080 bytes; AVR: up to 14272 | | Starts an update over USB (default target CYD). |
| `SYSTem:UPDate:LOCal:DATA <block>` | a definite-length block, e.g. `#41024…` | | The next part of the image, in order. Confirm each with `*OPC?` before sending the next (the serial buffer is small). |
| `SYSTem:UPDate:LOCal:END` | | | Checks the size and SHA-256 (-224 if wrong). CYD: checks the image and selects it; restart with `SYST:REB`. AVR: writes it through the bootloader (about 10 s). |
| `SYSTem:UPDate:LOCal:ABORt` | | | Abandons a USB update. The running firmware is untouched. |
| `SYSTem:REBoot` | | | Restarts the CYD. |

**USB only:** setting `SYST:UPD:URL`, the `SYST:UPD:LOC:*` commands and `DIAG:OTA:FAILNEXT` answer -203 (Command
protected) over TCP and the web page. TCP 5025 has no password, so nothing that can bring in an image of its own
is reachable from the network. Checking for and installing a release work everywhere.

Update errors: -203 USB only (above), -221 busy or nothing to install, -222 too big, -224 bad size, hash or image, -240 the download,
the flash write or the AVR link failed (the words in `SYST:UPD:STAT?` say which).

## Levels and the ±5 V rule

The output must stay within ±5 V, so a setting is refused (-222, nothing changes) when either of these holds:

- `|offset| + Vpp/2 > 5`;
- the offset can't be reached at that amplitude.

The offset pot sits in front of the gain stage, so the offset range scales with the amplitude: about
−2.6·G to +2.5·G, where G = Vpp/5. At 1 Vpp the offset can go to about ±0.5 V. At 0 Vpp only offset 0 is allowed.

To change both values, order the commands so that each step is legal on its own. Lower first, then raise:
`VOLT:OFFS 0;VOLT 8;VOLT:OFFS 1`.

Inside the instrument, every change moves the pots in the safe order: amplitude down first, then offset, then
amplitude up. At power-up both pots are homed with the amplitude first.

Until phase 2 calibration, the amplitude and offset come from the nominal circuit model and can be off by 10% or
more. `CAL:STAT?` reports `NOMINAL` until then.

## The web page's WebSocket

The web page sends the same SCPI commands, over a WebSocket on port 81 (`ws://cyd-dds.local:81/`). A client of
your own can use it too.

- **Requests:** each text frame is `{"id":<int>,"cmd":"<one SCPI line>"}`. The line must not contain CR or LF,
  and must be at most 2048 bytes.
- **Replies:** `{"t":"r","id":<id>,"r":"<reply>","e":<code>,"m":"<error text>"}`.
  - `e` is 0 unless that line caused an error.
  - The error also stays in the shared `SYST:ERR?` queue.
- **Pushed messages:** the CYD sends `{"t":"state",...}` on connect and after any change, from any source, at
  most every 0.1 s. It sends `{"t":"info",...}` on connect and every 5 s.
- **Origin check:** a browser connection must come from a page this CYD served. Its Origin must be
  `cyd-dds.local` or the CYD's IP address. Clients that send no Origin header, such as scripts, aren't checked.
- **Password:** with a page password set, `GET /api/token` (Basic auth, user `cyd`) returns a token. Connect
  with `ws://cyd-dds.local:81/?t=<token>`.

## Errors

| Code | Meaning |
|---|---|
| -100 | Command error |
| -102 | Syntax error, including a line too long |
| -104 | Data type error: a string where a number was expected, bad hex |
| -108 | Too many parameters |
| -109 | Missing parameter |
| -113 | Undefined header, or a query-only command used as a command (or the reverse) |
| -131 | Unknown unit |
| -222 | Out of range, including the ±5 V rule |
| -224 | Illegal value: unknown word, empty preset |
| -240 | Hardware error: the ATmega16 did not answer. The pot positions become unknown and are re-homed on the next change. |
| -310 | Too many TCP clients (sent to the third client, which is then disconnected) |
| -350 | Queue overflow: more than 10 errors unread |

## Diagnostics (bench use)

These commands go around the instrument model. Use them for link testing only.

| Command | Returns |
|---|---|
| `DIAG:PING?` | `<protocol>,<AVR major>,<AVR minor>` |
| `DIAG:LINK? "<hex frame>"` | `<status hex>,<payload hex or ->`. Takes a raw link command (see `avr-firmware/src/proto.h`). POT_STEP is refused; use `DIAG:POT` instead. |
| `DIAG:STAT?` | `running,mode,increment,avr_link_errors,wave_id` |
| `DIAG:INFO?` | The CYD's count of failed link attempts since boot |
| `DIAG:POT A\|O,<0-99>` | Moves one pot directly. This bypasses the safety order. |
| `DIAG:POTHOME` | Homes the amplitude pot, then the offset pot. |
| `DIAG:LINKABORT` | Starts a frame and abandons it, to test the AVR's timeout recovery. |
| `DIAG:TOUCH x,y[,ms]` | Presses the touchscreen at screen pixel x,y for ms milliseconds (default 120), as if touched. Used by `bench/ui_check.py`. |
| `DIAG:TOUCHCAL DEFAULT\|CLEAR` / `DIAG:TOUCHCAL?` | Stores the default touch calibration (and leaves the calibration screen), or clears it so calibration runs at the next start. The query returns `1` if a calibration is stored. |
| `DIAG:HEAP?` | `<free bytes>,<largest free block>` |
| `DIAG:WEB?` | `<files>,<bytes>`: the web page files built into the firmware, and their gzipped size. |
| `DIAG:OTA?` | `<slot>,<state>,<seconds left>`: the running slot (`ota_0`/`ota_1`), its state (`VALID`, `PENDING`, `UNDEFINED` after a USB flash, …) and the seconds left for a pending image's health check, or -1. |
| `DIAG:OTA:FAILNEXT` | Makes the next pending image fail its health check (15 s after it starts), to test the rollback. |
| `DIAG:SCREEN?` | **USB only.** Answers with a `#6153600` block: 240 rows of 320 pixels, RGB565, big-endian. `bench/screenshot.py` saves it as a PNG. Takes about 14 s. |
