# Phase 4: touch UI (LVGL), implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An LVGL 9 touch UI on the CYD's 320×240 screen, in OpenOWON's themes, acting only through the phase 3
instrument model.

**Architecture:**
- **Pure logic** goes in host-tested `lib/ui_model`: the theme palettes, number formatting, the keypad entry
  model and the 3-point touch calibration math.
- **Screens** go in `src/ui/` (LVGL widgets, built on the model).
- **Display and touch drivers** go in `src/display.cpp`: TFT_eSPI flush, XPT2046 on its own SPI bus,
  backlight PWM.
- **Diagnostics** let the UI be tested with nobody at the bench: `DIAG:TOUCH` injects taps and `DIAG:SCREEN?`
  streams the screen back.
- **Everything runs in Arduino `loop()`**, which already owns the instrument.

**Tech Stack:** LVGL 9.5.0 (pinned), TFT_eSPI 2.5.x, paulstoffregen/XPT2046_Touchscreen, Unity native tests,
Python bench.

**Spec:** `docs/superpowers/specs/2026-12-17-phases3-5-design.md` (sections 5 and 6, plus 1 for ownership).

## Global Constraints

- **Screen:** 320×240 landscape (rotation 1). Touch on CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36. Backlight on
  GPIO21.
- **Themes:** Bench (default), Studio, Synthwave, Paper, Phosphor, Dark, Amber. Colours are copied from OpenOWON's
  `esp32/web/css/app.css`: bg, card, card2, line, text, text2, muted, dim, accent, ink, bad.
- **Style:**
  - the main reading is a large tabular number with its unit in the accent colour;
  - labels are small uppercase in the dim colour;
  - cards are rounded, with a 1 px line;
  - a selected segment is accent-filled with ink-coloured text.
- **Home screen:**
  - top strip: brand `CYD DDS` (DDS in the accent colour), Wi-Fi dot, `NOMINAL` badge, sweep / presets /
    settings buttons;
  - the frequency reading (tap for the keypad);
  - waveform segments as icons;
  - amplitude and offset (tap for the keypad);
  - a big OUTPUT toggle.
- **Keypad:**
  - digits, `.`, `±` (offset only), backspace, unit keys (Hz/kHz, or V/mV), OK, Cancel;
  - an out-of-range value is refused with a message showing the allowed range.
- **Sweep screen:** start, stop, time, LIN/LOG, on/off.
- **Presets:** 10 slots. Tap to recall, long-press (≥ 600 ms) to save.
- **Settings:**
  - Wi-Fi status, plus "Start setup hotspot";
  - theme, and brightness (10–100 %);
  - touch calibration;
  - versions (CYD/AVR);
  - updates, shown as "Phase 5b" and disabled.
- **First boot:** with no calibration stored, the 3-point calibration screen runs. The calibration is stored in
  NVS, namespace `ui`, as is the theme (`theme`) and brightness (`bright`).
- **New SCPI:**
  - `DISPlay:THEMe BENCH|STUDIO|SYNTH|PAPER|PHOSPHOR|DARK|AMBER` (+ query);
  - `DISPlay:BRIGhtness 10-100` (+ query);
  - `DIAG:TOUCH x,y[,ms]` (screen coordinates, default 120 ms);
  - `DIAG:TOUCHCAL DEFAULT|CLEAR`;
  - `DIAG:SCREEN?` over USB only: a `#6153600` block of RGB565 big-endian rows.
- **UI errors** show as a toast with the SCPI error's text. -240 reads "AVR not answering".
- **RAM:** LVGL heap ≤ 48 KB, one 320×20 draw buffer. At least 100 KB of heap must stay free after boot (for TLS
  in 5b).

## Review Focus

1. **The UI and SCPI disagree after a change from the other side.** The UI must refresh from `inst.state()` on
   every change event, including after a refused change (-222/-240) that leaves the state as it was. Test: inject a
   tap, then query over SCPI; change over SCPI, then screenshot (Task 3).
2. **Keypad edge input:**
   - several dots, a leading dot, empty OK, an overlong entry, `±` on fields that can't be negative;
   - values just outside the range (250000.01 Hz, 0.009 Hz);
   - entering the unit after the digits.

   Test in Task 1.
3. **Touch calibration with bad points:** collinear or repeated taps must be rejected rather than stored. A stored
   blob of the wrong size or version must fall back to the calibration screen. Test in Task 1 (math) and Task 2
   (blob).
4. **Theme change while a modal (keypad) is open:** it must not crash or leave stale styles. The screens are
   rebuilt and the modal closed. Test with injected taps in Task 3.
5. **Heap after building every screen:** take a heap reading after visiting every screen (Task 3, via
   `DIAG:HEAP?`). It must stay ≥ 100 KB free, and the number is recorded.

---

### Task 1: UI model (`lib/ui_model`)

**Files:** `cyd-firmware/lib/ui_model/{themes.h,themes.cpp,format.h,format.cpp,keyentry.h,keyentry.cpp,touchcal.h,touchcal.cpp}`.
Test: `test/test_ui_model/test_main.cpp`.

**Interfaces (produces):**
```cpp
struct Palette { const char *name; uint32_t bg, card, card2, line, text, text2, muted, dim, accent, ink, bad; };
extern const Palette THEMES[]; constexpr int THEME_COUNT = 7;            // index 0 = BENCH
int theme_index(const std::string &name);                               // case-insensitive, -1 if unknown
struct Reading { std::string value, unit; };
Reading format_freq(double hz);      // 7 significant digits; Hz below 1 kHz, else kHz; decimals = 7 - integer digits (0..6)
Reading format_vpp(double v);        // "%.3f", "Vpp"
Reading format_offset(double v);     // "%+.3f", "V"
Reading format_seconds(double s);    // "%.2f" s (below 100 s), else "%.0f"
class KeyEntry {
 public:
  KeyEntry(double min, double max, bool allow_negative, size_t max_chars = 10);
  void press(char k);               // '0'-'9', '.', '-' (toggles sign), '<' backspace; anything else ignored
  const std::string &text() const;  // what the user sees, e.g. "-12.5" ("0" when empty)
  bool value(double multiplier, double *out, std::string *err) const;   // false + err ("Range 0.01 Hz - 250 kHz" given by caller's label) when empty or outside min..max
  std::string range_label;           // set by the caller, used in err
};
struct TouchCal { float a, b, c, d, e, f; };   // sx = a*rx + b*ry + c ; sy = d*rx + e*ry + f
bool touchcal_solve(const int raw[3][2], const int screen[3][2], TouchCal *out);   // false if degenerate (|det| tiny)
void touchcal_apply(const TouchCal &c, int rx, int ry, int *sx, int *sy);          // clamps to 0..319 / 0..239
TouchCal touchcal_default();   // typical CYD: raw x 200..3700 -> 0..319, raw y 240..3800 -> 0..239
```

- [ ] **Step 1: Write the failing tests:**
  - themes: there are 7, `THEMES[0].name` is `"BENCH"`, bench accent is `0x38bdf8`, `theme_index("synth")` gives
    2, `theme_index("x")` gives -1, and the names are unique.
  - `format_freq`:
    - 1000 gives `{"1.000000","kHz"}`;
    - 250000 gives `{"250.0000","kHz"}`;
    - 999.5 gives `{"999.5000","Hz"}`;
    - 0.01 gives `{"0.010000","Hz"}`;
    - 12345.678 gives `{"12.34568","kHz"}`.
  - other formats: `format_offset(-0.5)` gives `{"-0.500","V"}`, `format_vpp(2)` gives `{"2.000","Vpp"}`,
    `format_seconds(1.5)` gives `"1.50"`.
  - KeyEntry:
    - "1.5" with ×1000 gives 1500;
    - a second '.' is ignored;
    - a leading '.' shows "0.";
    - backspace to empty shows "0" and `value` fails with "Enter a value";
    - '-' is ignored when negatives aren't allowed, and toggles the sign when they are;
    - 11 digits are capped at 10;
    - with min 0.01 and max 250000: "250000.01" fails with an error containing the range label, and "0.009"
      fails.
  - touchcal:
    - a synthetic transform (a=0.08, b=0, c=-16, d=0, e=0.066, f=-16) is recovered to 1e-3 from 3 points;
    - collinear points return false, and repeated points return false;
    - apply clamps out-of-range values to the screen.
- [ ] **Step 2: Run** `pio test -e native -f test_ui_model`. Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** all native tests. Expected: PASS.
- [ ] **Step 5: Commit** `cyd: UI model (themes, formatting, keypad entry, touch calibration)`.

### Task 2: LVGL, display, touch and diagnostics

**Files:**
- Create `cyd-firmware/include/lv_conf.h`, `src/display.h/.cpp`, `src/ui_settings.h/.cpp` (NVS `ui`: theme,
  bright, cal blob {u8 version=1; TouchCal}), and `bench/screenshot.py` (with a test in
  `bench/tests/test_screenshot.py`).
- Modify `platformio.ini`, `src/main.cpp`, and `lib/commands` (the `SysInfo` hooks `theme_get/theme_set`,
  `bright_get/bright_set`, plus their tests).

**Interfaces:**
```cpp
// display.h
void display_begin();                       // TFT, LVGL, draw buffer, touch indev, backlight
void display_poll(uint32_t now);            // lv_timer_handler + injected-touch expiry
void display_inject(int x, int y, uint32_t ms);
void display_set_cal(const TouchCal &c, bool valid);
bool display_raw_touch(int *rx, int *ry);   // averaged raw sample while pressed (for calibration)
void display_backlight(int percent);
void display_stream_screen(Print &out);     // "#6153600" + 240 rows × 320 px RGB565 big-endian
// SysInfo additions (lib/commands)
std::function<std::string()> theme_get; std::function<int(const std::string&)> theme_set;   // 0 / -224
std::function<int()> bright_get; std::function<int(int)> bright_set;                         // 0 / -222
```
- `bench/screenshot.py --out file.png`:
  - sends `DIAG:SCREEN?`, reads the block and writes a PNG;
  - the PNG writer is pure Python (zlib + struct), with `rgb565_to_rgb888(bytes) -> bytes` and
    `write_png(path, w, h, rgb)`.

- [ ] **Step 1: Write the failing tests:**
  - `test_commands`:
    - `DISP:THEM SYNTH;DISP:THEM?` gives `SYNTH`; `DISP:THEM FOO` gives -224;
    - `DISP:BRIG 50;DISP:BRIG?` gives `50`; `DISP:BRIG 5` gives -222.
  - `bench/tests/test_screenshot.py`:
    - RGB565 0xF800 converts to (255,0,0) and 0x07E0 to (0,255,0);
    - a 2×1 PNG starts with the PNG signature and decodes back with zlib to the right row bytes.
- [ ] **Step 2: Run** both suites. Expected: FAIL.
- [ ] **Step 3: Implement:**
  - `lv_conf.h`: LV_COLOR_DEPTH 16, LV_MEM_SIZE 48K, Montserrat 12/14/16/20/28/40, `lv_tick_set_cb(millis)`.
  - Our own flush callback (`pushColors` with swap) on our own TFT_eSPI object, so `readRect` can serve
    `DIAG:SCREEN?`.
  - XPT2046 on its own `SPIClass(VSPI)`, z > 400 counts as a press, raw averaged over 4 samples.
  - Injected touches take priority over real ones.
  - Backlight through LEDC on GPIO21 (core 3.x `ledcAttach`/`ledcWrite`).
  - main: the `DIAG:TOUCH`, `DIAG:TOUCHCAL` and `DIAG:HEAP?` handlers are added to the parser. `DIAG:SCREEN?` is
    intercepted in the serial path before the parser.
- [ ] **Step 4: Run** native and bench tests. Expected: PASS. Then run `pio run -e cyd`. Expected: SUCCESS.
- [ ] **Step 5: Hardware check:**
  - flash, then run `screenshot.py --out /tmp/x.png`;
  - expected: an image of the placeholder screen with the right colours (inspect it).
  - `DIAG:HEAP?` must be ≥ 100000.
- [ ] **Step 6: Commit** `cyd: LVGL display, XPT2046 touch, backlight, screen capture and touch injection`.

### Task 3: Screens

**Files:**
- Create `cyd-firmware/src/ui/{ui.h,ui.cpp,theme.cpp,widgets.cpp,home.cpp,keypad.cpp,sweep.cpp,presets.cpp,settings.cpp,calib.cpp}`.
- Modify `lib/instrument` (`bool peek(int slot, State &s)`, tested), `src/net.*` (`net_start_setup()`) and
  `src/main.cpp`.

**Interfaces:**
```cpp
void ui_begin(Instrument &inst, scpi::Parser &parser);  // builds screens for the stored theme; runs calibration first if none stored
void ui_refresh();                                       // from inst.state(); called on every change event
void ui_tick(uint32_t now);                              // Wi-Fi dot, AVR state, toast expiry (every 500 ms)
void ui_set_theme(int index);                            // rebuild screens, close any modal
int ui_theme();
```
- Every UI action calls the Instrument setter, shows a toast on a non-zero result, then calls `ui_refresh()`.
- Tabular reading: a row of fixed-width cells, one label per character (cell width = the width of '0' in the
  font).
- Waveform icons: `lv_line` points per wave (sine 12 points, square, triangle, ramp, falling ramp, ECG pulse,
  noise zigzag), plus `USR` as text.

- [ ] **Step 1: Write the failing test** (`test_instrument`): after `save(2)`, `peek(2, s)` returns true with
  the saved state and sends no link frames. `peek(5, s)` on an empty slot returns false.
- [ ] **Step 2: Run.** Expected: FAIL. Implement `peek`. Run. Expected: PASS.
- [ ] **Step 3: Implement the screens.** Build. Expected: SUCCESS.
- [ ] **Step 4: Hardware check with injected touches and screenshots** (`bench/ui_check.py`, a script that
  sends taps and SCPI and saves PNGs to `bench/runs/<run>/`):
  - home renders;
  - tap the frequency, then keypad `2`,`5`,`kHz`: `FREQ?` gives `25000`, or a -240 toast if the AVR is away;
  - tap SQU: `FUNC?` gives `SQU` (or the -240 toast);
  - `FREQ 1234` over SCPI: the screenshot shows `1.234000 kHz`;
  - visit sweep, presets and settings, each with a screenshot;
  - in settings, switch the theme to Paper with the keypad open elsewhere, without a crash;
  - `DIAG:HEAP?` after visiting every screen ≥ 100000 (recorded).
  - Look at every PNG.
- [ ] **Step 5: Commit** `cyd: touch UI screens (home, keypad, sweep, presets, settings, calibration)`.

### Task 4: Documentation

**Files:** Create `docs/user-guide.md` (the touch UI, Wi-Fi setup, presets, sweep and the levels note, with
screenshots in `docs/img/`) and `docs/bringup-phase4.md` (results, heap, open checks). Modify `docs/scpi.md`
(DISP and the new DIAG commands).

- [ ] Write them, embed the PNGs from Task 3, then commit `docs: user guide (touch UI) and phase 4 bring-up`.
