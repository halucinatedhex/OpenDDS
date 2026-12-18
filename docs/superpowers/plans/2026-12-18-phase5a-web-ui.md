# Phase 5a: web UI, implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A web page served by the CYD, styled after OpenOWON's page, that controls the generator live over one
WebSocket and stays in step with the touchscreen and SCPI.

**Architecture:**
- **Device side:** a host-tested `lib/webapi` turns WebSocket messages into SCPI lines run through the shared
  parser, and turns instrument state into pushed JSON.
- **Page:** plain HTML/CSS/JS in `cyd-firmware/web/`, gzipped into a generated header at build time by a
  PlatformIO pre-script. `WebServer` (port 80, already there) serves it, and `links2004/WebSockets` (port 81)
  carries the live link.
- **Ownership:** both servers are polled from `loop()`, so there is still a single owner of the instrument.

**Tech Stack:** C++17, Unity; links2004/WebSockets 2.7.3; vanilla JS (no framework); Python 3.9 pytest for page
structure and embedding; macOS JavaScriptCore `jsc` for the JS logic tests (no Node on this machine).

**Spec:** `docs/superpowers/specs/2026-12-17-phases3-5-design.md` sections 5 and 7 (and 1).

## Global Constraints

- **Look:** OpenOWON's themes and base styles, from `esp32/web/css/app.css`: variables `--bg` … `--bad`, plus
  `.bar .brand .dot .card .lbl .seg .btn .icon .drawer .row .tg`. Seven themes: bench (default), studio, synth,
  paper, phosphor, dark and amber. The page theme is the device's `DISP:THEM` setting.
- **Top bar:** `CYD<b>DDS</b>`, a connection dot and text, a theme selector and a gear that opens the drawer.
  Below it, a banner row for messages.
- **Output card:**
  - waveform buttons;
  - the frequency reading, which can be edited (click, type a number with a unit, Enter);
  - a side column with amplitude, offset and a `NOMINAL` tag, both editable;
  - a control row with OUTPUT, SYNC, an HS frequency field and HS on/off.
- **Waveform card:**
  - a canvas preview of the active table;
  - upload a user wave from a CSV of 256 values (0–255), or draw one freehand on the canvas, then send it;
  - the built-in previews are computed in JS, and ECG uses a copy of the AVR table.
- **Sweep and presets card:** start/stop/time fields, LIN/LOG, sweep on/off; slots 0–9 with recall and save, each
  showing its summary.
- **Drawer:**
  - Wi-Fi: status and IP, "Change network" (opens `/setup.html`), page password (set/clear);
  - Updates: "Check now", disabled with the note "phase 5b";
  - Firmware: CYD and AVR versions;
  - Calibration: `CAL:STAT?`;
  - SCPI console: a line input and a log of replies.
- **Protocol (WebSocket, port 81, text frames, JSON):**
  - page → device: `{"id":<int>,"cmd":"<SCPI line>"}`.
  - device → page: `{"t":"r","id":<int>,"r":"<reply>","e":<code>,"m":"<error text>"}`, where `e` is 0 when the
    line queued no error.
  - device → page, on connect and after every change: `{"t":"state", ...}` with freq, wave, vpp, offset, output,
    sync, hs, hs_freq, sweep, sw_start, sw_stop, sw_time, sw_log.
  - device → page, on connect and every 5 s: `{"t":"info","cyd":…,"avr":…,"theme":…,"cal":…,"ip":…,"net":…,"pw":<bool>}`.
- **Page password** (optional, NVS `web/pass`):
  - when it is set, the page and `/api/token` need HTTP Basic auth (user `cyd`);
  - the WebSocket needs `?t=<token>` from `/api/token`, a random token made at boot;
  - TCP 5025 stays open.
- **Routes:**
  - with no network stored (hotspot only), `/` serves `setup.html`;
  - otherwise it serves `index.html`;
  - `/setup.html` is always available;
  - `/save` (POST) is kept;
  - assets are served gzipped with `Content-Encoding: gzip` and their MIME type.
- **New SCPI:**
  - `[SOUR:]DATA:USER?`, which returns 256 comma-separated values;
  - `MEMory:STATe:VALid? n`, which returns `1`/`0`;
  - `MEMory:STATe:SUMMary? n`, which returns `<freq>,<wave>,<vpp>,<offset>` or `""`;
  - `SYSTem:COMMunicate:LAN:WPASsword "<pw>"` (empty clears it) and `:WPASsword?` (`1`/`0`, never the password);
  - `DIAG:WEB?`, which returns `<asset count>,<total gz bytes>`.
- **Parser addition:** `errors_pushed()` (a monotonic count) and `last_error()` (code), so a web reply can carry
  the error its own line caused without popping another client's.
- **No outward network access**, and no CDN: everything is served from the CYD.

## Review Focus

1. **Malformed or hostile WebSocket messages:** not JSON, missing `cmd`, a huge `id`, a `cmd` containing newlines,
   a 4 KB `cmd`. Each must give an error reply or be ignored, never crash, and never run more than one SCPI line.
   Test in Task 1.
2. **JSON escaping of replies:** quotes, backslashes and control characters in SCPI replies, for example an error
   text or an SSID with `"`. Test in Task 1.
3. **Two pages open at once, plus the touchscreen:** a change from one must be pushed to all. Broadcast on every
   change event (Task 3). Not testable without a network tonight, so it goes on the owner's check list.
4. **Page password:** when it is set, a WebSocket connection without the token gets closed. `WPAS?` never reveals
   the password. Test the token check as a pure function in Task 1.
5. **Bad user-wave CSV:** 255 or 257 values, a value of 256, -1, blanks or a trailing newline. It must be refused
   with a message before anything is sent. Test in the jsc logic tests (Task 2).

---

### Task 1: `lib/webapi` and the new SCPI commands

**Files:**
- Create `cyd-firmware/lib/webapi/webapi.h/.cpp` and `test/test_webapi/test_main.cpp`.
- Modify `lib/scpi` (`errors_pushed`, `last_error`, with tests), `lib/commands` (the new commands, with tests;
  `NetInfo` gains `set_page_pass` and `has_page_pass`), and `lib/instrument` if needed.

**Interfaces:**
```cpp
namespace webapi {
std::string json_escape(const std::string &s);
std::string state_json(const State &s);
std::string info_json(const std::string &cyd, const std::string &avr, const std::string &theme, const std::string &cal,
                      const std::string &ip, const std::string &net, bool pw);
// Runs one message's SCPI line; returns the reply JSON ("" when the message is to be ignored).
std::string handle(const std::string &msg, scpi::Parser &p);
bool token_ok(const std::string &url, const std::string &token);   // url like "/?t=abc"; empty token = no password
}
```
`handle` reads `id` (integer, |id| < 1e9) and `cmd` (string ≤ 2048 bytes). A cmd containing CR/LF gives -102 and
is not run. Bad JSON gives `{"t":"r","id":0,"e":-102,...}`.

- [ ] **Step 1: Write the failing tests:**
  - `test_webapi`: escaping (`"` `\` and `\n`, plus 0x01 as `\u0001`); `state_json` contains `"freq":1000` and
    `"wave":"SIN"`; `handle` covers:
    - a query reply;
    - an error reply with code and text;
    - bad JSON;
    - a missing cmd;
    - a newline in cmd;
    - an overlong cmd;
    - a huge id.
  - `token_ok`: an empty token means anything passes; otherwise the `t` parameter must match exactly.
  - `test_scpi`: `errors_pushed` counts every push, including overflow, and `last_error` gives the most recent
    code.
  - `test_commands`: `DATA:USER?` round-trips a CSV; `MEM:STAT:VAL? 3` and `:SUMM? 3`; `WPAS` set, query, clear;
    `DIAG:WEB?` without a hook gives -113.
- [ ] **Step 2: Run** `pio test -e native`. Expected: FAIL.
- [ ] **Step 3: Implement.** Expected after: PASS.
- [ ] **Step 4: Commit** `cyd: web API (message handling, state JSON) and SCPI for the web page`.

### Task 2: The page and its build-time embedding

**Files:**
- Create in `cyd-firmware/web/`: `index.html`, `setup.html`, `css/app.css`, `js/logic.js` (no DOM: formatting,
  wave previews, CSV parsing, message building), and `js/app.js` (DOM).
- Create `web/test/test_web.py` (pytest: structure, themes, embedding) and `web/test/logic_test.js` (jsc), plus
  `cyd-firmware/scripts/embed_web.py`, which generates `src/generated/web_assets.h` and is git-ignored.

**Interfaces:**
- `embed_web.build_header(files: dict[path->bytes]) -> str` generates the C++ header:
  `struct WebAsset { const char *path, *mime; const uint8_t *gz; size_t len; }; extern const WebAsset WEB_ASSETS[]; extern const size_t WEB_ASSET_COUNT;`
- JS logic: `DDS.formatFreq(hz)` (same as the C++ `format_freq`), `DDS.waveTable(name)` (256 values),
  `DDS.parseCsv(text)` (returns `{ok, values | error}`), and `DDS.msg(id, cmd)`.

- [ ] **Step 1: Write the failing tests:**
  - pytest:
    - every `$('id')` / `getElementById('id')` in app.js exists in index.html;
    - app.css defines the 7 themes, each with all 11 base variables;
    - the gzipped header round-trips a file;
    - each path has the right MIME type;
    - `/index.html` and `/setup.html` are present.
  - jsc:
    - `formatFreq(1000)` gives `["1.000000","kHz"]`, and the other cases match the C++ tests;
    - `waveTable("SIN")[64]` is about 255;
    - `parseCsv` accepts 256 values, and rejects 255, 257, 256, -1, `a` and blanks, each with a message;
    - app.js loads with a stub DOM without throwing.
- [ ] **Step 2: Run** `.venv/bin/python -m pytest cyd-firmware/web/test` and the jsc test. Expected: FAIL.
- [ ] **Step 3: Implement the page.** Expected after: PASS.
- [ ] **Step 4: Commit** `web: CYD-DDS page in OpenOWON's style, with build-time embedding`.

### Task 3: Serve it from the CYD

**Files:** modify `cyd-firmware/src/net.cpp/.h`, `src/main.cpp` and `platformio.ini` (lib_deps
`links2004/WebSockets@2.7.3`, `extra_scripts = pre:scripts/embed_web.py`), and `.gitignore`.

- [ ] **Step 1: Implement:**
  - assets served from `WEB_ASSETS`, plus the routes above;
  - `/api/token`;
  - Basic auth when a password is set;
  - a WebSocket server on 81: the token is checked on connect, then state and info are sent; text frames go to
    `webapi::handle`;
  - state is broadcast on every instrument change and theme change; info every 5 s;
  - `DIAG:WEB?`.
- [ ] **Step 2: Build.** Expected: SUCCESS, flash under 1.875 MB. Then flash and check over USB: `DIAG:WEB?`
  gives the asset count and bytes, `DIAG:HEAP?` stays ≥ 100 KB free, and `*IDN?` works.
- [ ] **Step 3: Commit** `cyd: serve the web UI and its WebSocket`.

### Task 4: Docs

- [ ] Update `docs/user-guide.md` (a web page section) and `docs/scpi.md` (the new commands). Create
  `docs/bringup-phase5a.md`: results, and the owner's check list (phone on the hotspot, two pages at once,
  password). Commit `docs: web UI guide and phase 5a bring-up`.
