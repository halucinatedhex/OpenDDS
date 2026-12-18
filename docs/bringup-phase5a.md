# Phase 5a bring-up: web UI (2026-12-18)

Branch `phase5a-web-ui`, built on `phase4-touch-ui`. Plan: `docs/superpowers/plans/2026-12-18-phase5a-web-ui.md`.
The page is in `cyd-firmware/web/`. The build gzips it into the firmware (`scripts/embed_web.py`).

## What was checked overnight

These checks used USB only. The Mac can't reach the CYD's network: no Wi-Fi network is stored, and the Mac was
kept off the CYD's hotspot.

| Check | Result |
|---|---|
| Host tests, CYD `lib/*` | 65/65. These include the WebSocket messages: bad JSON, a missing `cmd`, a newline in `cmd`, a 2 KB+ `cmd`, a huge `id`, JSON escaping, and the token check. |
| Web tests (`.venv/bin/python -m pytest cyd-firmware/web/test`) | 7/7 |
| … what they cover | Every id the script uses exists in the page. Every theme has every colour. There are no outside resources. The wave previews match the AVR's tables. The embedding round-trips. The JS logic tests (formatting matches the touchscreen; CSV refusals) and a page-load test run under macOS JavaScriptCore against a stub DOM. |
| Firmware build | Flash 1.51 MB of 1.875 MB (77%). Static RAM 67 KB. |
| On the CYD | `DIAG:WEB?` gives `5,15052`: 5 files, 15 KB gzipped. Heap: 115 KB free, largest block 63 KB. `WPAS` set, query and clear work. `MEM:STAT:SUMM?`, `MEM:STAT:VAL?` and `DATA:USER?` answer. |

## Owner's check list

1. Put the CYD on your network: use the hotspot from a phone, or `SYST:COMM:LAN:SSID "net","pass"` over USB.
2. Open `http://cyd-dds.local`.
   - The page should load in the touchscreen's theme, with a green dot.
   - Change the frequency on the page: the touchscreen follows. Tap a waveform on the touchscreen: the page
     follows.
3. Open the page in two browsers at once. A change in either one shows in both.
4. Try each theme on the page; the touchscreen changes too. Check the page on a phone, where it switches to one
   column.
5. **User wave:** draw one and send it, and load a CSV (`bench/` has none yet; any 256 numbers will do). Check
   the waveform on the scope. A 255-value file must be refused, with the reason.
6. **Page password:** set one in ⚙. Reload: the browser should ask (user `cyd`). Clear it over USB with
   `SYST:COMM:LAN:WPAS ""`.
7. With the AVR powered down, the page should show the "waveform chip isn't answering" banner within 5 s.

## Security hardening (from the self-review)

Browsers don't apply their same-origin rule to WebSockets, form posts or plain TCP. Without these fixes, any web
site open on a computer on the bench network could have driven the generator.

- **The WebSocket and `/save`** accept a browser only when its Origin is this CYD. `/save` changes the Wi-Fi.
- **TCP port 5025** drops a client whose first line is an HTTP request (`POST / HTTP/1.1`), before the body can
  run as SCPI.
- **Pushed text is always valid UTF-8.** An odd byte in an SSID would otherwise make browsers drop the page's
  connection over and over.

To confirm the TCP behaviour, run `curl -m 2 -d 'OUTP ON' http://cyd-dds.local:5025/`. It should get no reply,
and `OUTP?` should still read 0.

## Decisions taken during the build

- **The JS tests run in JavaScriptCore**, because there is no Node on this machine.
- **The setup page** is still the one generated on the CYD, which lists the networks it can see.
- **The wave previews** are generated from the AVR's own tables.
- **Each preset slot has a Save button** (instead of press-and-hold).
- **State pushes are coalesced** to one per 0.1 s.
- **The password also guards** the Wi-Fi setup page.
