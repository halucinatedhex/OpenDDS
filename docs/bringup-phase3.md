# Phase 3 bring-up: SCPI (2026-12-18)

Branch `phase3-scpi`. Plan: `docs/superpowers/plans/2026-12-17-phase3-scpi.md`. Reference: `docs/scpi.md`.

## Results

| Check | Result |
|---|---|
| Host tests | CYD `lib/*`: 47/47. Bench: 52/52. |
| `phase3_scpi.py --run scpi1` (USB, scope on the DAC node) | **40/40 PASS** |
| … round trips and error codes | 20 round trips and 13 error cases, each returning its expected code. |
| … presets | `*SAV 9` / `*RCL 9` restored `4321;TRI;2;0.25`. |
| … scope, output on | 1 kHz measured as 1000.0 Hz. |
| … scope, output off | 0.12 Vpp, the scope's noise floor. |
| … scope, sweep | 200 Hz → 2 kHz linear over 30 s, read every 4 s: 500, 757, 1000, 1250 Hz. |
| … fuzz | 1000 random valid commands, each read back: 0 mismatches. |
| `phase1_soak.py --cycles 2000` through SCPI | 0 failures and 0 retries in 8012 transactions. About 40 ms per SCPI exchange. |
| `*IDN?` | `CYD-DDS,DDS-1,48E729977CD8,0.3.0-dev/0.1` |
| Wi-Fi | No network saved, so the hotspot is up: `AP CYD-DDS-7CD8` at 192.168.4.1. |

## Still to check by hand

- **The fixed build on hardware.** The line-assembler fix (a huge block length no longer wedges the transport)
  passed its host tests, but the hardware rerun didn't happen: the bench lost power partway through. Run
  `bench/phase3_scpi.py --run scpi2`.
- **The setup hotspot.** From a phone, check that `CYD-DDS-7CD8` is visible and that `http://192.168.4.1` shows
  the setup page. macOS hides network names from scripts, and the Mac must not join the hotspot.
- **Wi-Fi and TCP.** Join your network (setup page, or `SYST:COMM:LAN:SSID "name","password"` over USB), then
  `printf '*IDN?\n' | nc cyd-dds.local 5025`.

## Decisions taken during the build

- **nvs is 20 KB, not 24 KB.** otadata has to end before the first app at 0x10000.
- **Longer lines, binary-safe blocks.** Lines may be 2048 bytes, so a 256-value CSV `DATA:USER` fits. The bytes
  inside `#` blocks pass through untouched, LF and 0xFF included.
- **One error queue** is shared by USB and the TCP clients.
- **`DIAG:LINK?` refuses POT_STEP.** Pot moves go through `DIAG:POT` so the positions stay tracked.
- **The bench client keeps the phase 1 raw helpers on `DIAG:LINK?`.** The phase 1 scripts still test the link
  frames, and `scpi()` is for instrument commands. Each line is followed by `*OPC?;:SYST:ERR?`, because a failing
  line is cut short.
- **A failed `*RST`/`*RCL` changes no state** even if some frames reached the AVR. The next change sends
  everything again.

## Deferred minors

- Units aren't checked per command, so `FREQ 5V` is taken as 5 Hz.
- Link failures during a sweep are counted but not reported.
- After the Wi-Fi network drops, the setup hotspot comes up at once rather than after 30 s.
- In hotspot-only mode, the setup page's network scan switches the radio to AP+STA. Not yet tried on hardware.
- A query given parameters ignores them.
- The AVR's link error count grows while SCK floats as the CYD is flashed or reset.
