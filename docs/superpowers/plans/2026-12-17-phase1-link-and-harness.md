# Phase 1: Link, Pass-through Firmware and Scope Harness Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The PC controls the DDS generator through the CYD over USB, the ATmega16 takes commands over the JP10
software link, and a Python harness measures the results with the Rigol, unattended and resumable.

**Architecture:**
- The ATmega16 runs a stripped fork of avr_dds_20. Its cycle-counted output loops exit when the CYD raises SCK
  (`sbis PINB,7`), and a polled software-SPI slave then exchanges CRC-checked frames.
- The CYD is a text-line pass-through on USB serial and the link master, bit-banged on GPIO 22/27/35.
- The harness talks to the CYD and to the scope (pyvisa-py) and writes checkpointed JSONL runs.

**Tech Stack:**
- ATmega16: avr-gcc 7.3 (PlatformIO's toolchain-atmelavr) with a plain Makefile; host unit tests with Apple clang.
- CYD: PlatformIO 6.2, Arduino-ESP32, TFT_eSPI, Unity native tests.
- Harness: Python 3.9 `.venv` with pyvisa, pyvisa-py, pyusb, pyserial, numpy, pytest.

**Spec:** `docs/superpowers/specs/2026-12-17-phase1-2-design.md` (phase 1 parts; X9C hardware and calibration are a
later plan). Board facts: `docs/phase0-checklist.md`. Decisions: `docs/decisions.md`.

## Global Constraints

- **Clock and frequency:** F_CPU = 16 000 000. Output loop = 10 cycles (plain), 15 cycles (with HS sync). 32-bit phase
  accumulator: `f = inc · 16e6 / (cycles · 2³²)`; `inc` is sent little-endian.
- **Frequency limits:** the max requested frequency is 250 000 Hz; requests ≤ 0 Hz, or above the limit, are errors.
- **Request frame:** `0xA5, cmd, len, payload[len], crc8`. **Reply frame:** `0xA5, status, len, payload[len], crc8`.
  CRC-8: poly 0x07, init 0x00, not reflected, computed over everything after the 0xA5. Max payload 65 bytes.
- **Status codes:** 0 OK, 1 BAD_CRC, 2 BAD_CMD, 3 BAD_LEN, 4 BAD_ARG.
- **Command codes:** PING 0x01, SET_INC 0x02, SEL_WAVE 0x03, LOAD_TABLE 0x04, RUN 0x05, STOP 0x06, SET_DAC 0x07,
  SET_HS 0x08, LCD 0x09, STATUS 0x0A, POT_STEP 0x0B.
- **Link pins:** CYD GPIO22 = SCK, GPIO27 = MOSI, GPIO35 = MISO (input-only). AVR side: PB7 SCK, PB5 MOSI, PB6 MISO.
  SPI mode 0, MSB first, 5 µs half-bit (100 kHz). The AVR aborts a frame if SCK doesn't change within 2 ms.
- **X9C pins on the AVR:** PD2 = U/D, PD3 = INC_A, PD4 = INC_O. Open-drain only: drive low, or input with pull-up for
  high. Never drive these pins high. Idle low. ≥ 10 µs per INC edge.
- **Serial:** USB serial at 115200 baud, lines end in `\n`.
- **Python:** code must run on Python 3.9 (no `match`, no `X | Y` type syntax).
- **Licence:** `avr-firmware/` is GPL-3.0 (fork of avr_dds_20); copy its LICENSE.
- **Toolchain paths:** `~/.platformio/penv/bin/pio`; avr-gcc in `~/.platformio/packages/toolchain-atmelavr/bin/`.
- **Owner approvals:**
  - Writing to the ATmega16 erases the locked stock firmware for good. Flash and fuse writes (lfuse 0x3F,
    hfuse 0xC9) happen only after the owner approves at that moment.
  - The DDS board is on a 12 V adapter. Never join the CYD's 5 V to JP10-2.

## Review Focus

1. **The CYD resets or aborts mid-frame.** The AVR must time out (2 ms), count the error, drop MISO and resume its
   previous state (running or idle). It must never hang with the output stopped. Covered by the abort test in Task 6.
2. **A POT_STEP whose reply is lost.** It must not be retried (that could double-step). The CYD marks that pot's
   position unknown and re-homes it downward, the safe direction. Covered in Task 4 tests.
3. **Malformed USB input:** bad hex, odd length, over-long lines, unknown words. The CYD replies `ERR ...` and sends
   nothing on the link. Covered in Task 4 tests.
4. **Flaky scope readings:** 9.9E37, `****`, timeouts, values that differ between reads. The driver retries, then
   raises `ScopeReadError`; runs record the point as skipped, never a bogus number. Covered in Task 5 tests.
5. **Harness restarted mid-run**, including a truncated last JSONL line. Finished points are skipped, with no
   duplicates and no crash. Covered in Task 5 tests.

---

### Task 1: Repo scaffold and the AVR protocol core (host-tested)

**Files:**
- Create: `avr-firmware/Makefile`, `avr-firmware/LICENSE` (GPL-3.0 text copied from avr_dds_20), `avr-firmware/src/proto.h`, `avr-firmware/src/proto.c`, `avr-firmware/test/test_proto.c`
- Create: `README.md` (one screen: layout, how to build/test each part)

**Interfaces:**
- Produces (`proto.h`):
  - `uint8_t crc8(const uint8_t *d, uint8_t n);`
  - `struct dds_ops { void (*set_inc)(uint32_t); void (*sel_wave)(uint8_t); void (*load_table)(uint8_t off, const uint8_t *d, uint8_t n); void (*run)(uint8_t mode); void (*stop)(uint8_t idle); void (*set_dac)(uint8_t); void (*set_hs)(uint8_t cs, uint16_t ocr); void (*lcd)(uint8_t row, const char *text16); void (*status)(uint8_t out9[9]); void (*pot_step)(uint8_t pot, uint8_t dir, uint8_t count); };`
  - `uint8_t proto_handle(const uint8_t *req, uint8_t n, uint8_t *rep, const struct dds_ops *ops);` returns the reply
    length. `rep` must hold 75 bytes.
  - STATUS payload (9 bytes): `running, mode, inc[4] LE, link_errors[2] LE, wave_id`.
  - Constants `PROTO_VERSION 1`, `FW_MAJOR 0`, `FW_MINOR 1`, `PROTO_MAX_PAYLOAD 65`, and the status/command codes from
    Global Constraints.

- [ ] **Step 1: Write the failing tests** in `test/test_proto.c` (plain C with an `assert`-style macro and a fake `dds_ops` that records calls):
  - `crc8("123456789", 9) == 0xF4`
  - PING `A5 01 00 crc` → reply `A5 00 03 01 00 01 crc`
  - SET_INC with payload `78 56 34 12` → `set_inc(0x12345678)` called once, status 0
  - Wrong CRC → status 1, no handler called
  - cmd 0x7F → status 2
  - SET_INC with len 3 → status 3
  - SEL_WAVE id 7 → status 4 (valid 0–6)
  - LOAD_TABLE off 200 + 64 bytes → status 4 (off + n must be ≤ 256), and n = 0 → status 3
  - RUN mode 2 → status 4
  - SET_HS cs 6 → status 4
  - LCD row 2 → status 4, and len ≠ 17 → status 3
  - POT_STEP count 0 → status 4, count 128 → status 4, pot 2 → status 4, dir 2 → status 4
  - STATUS → reply len 9, carrying what the fake `status()` wrote
  - Every reply ends with `crc8` over status..payload
- [ ] **Step 2: Run and see it fail.** `make -C avr-firmware test` → compile error (no proto.c).
- [ ] **Step 3: Implement** `proto.c`: table-free bitwise CRC; one `switch` on cmd with a per-command expected length
  (LOAD_TABLE: 2–65), argument checks, then the handler call.
- [ ] **Step 4: Run.** `make -C avr-firmware test` → `all proto tests passed`.
- [ ] **Step 5: Commit.** `git add avr-firmware README.md && git commit -m "avr: protocol core with host tests"`

### Task 2: ATmega16 firmware: output loops, link slave, HS, LCD, X9C stepping

**Files:**
- Create: `avr-firmware/src/main.c`, `avr-firmware/src/dds_loops.h`, `avr-firmware/src/wavetables.c/.h`,
  `avr-firmware/src/link.c/.h`, `avr-firmware/src/hs.c/.h`, `avr-firmware/src/x9c.c/.h`
- Copy: `avr-firmware/src/lcd_lib.c/.h` from avr_dds_20 (pins unchanged: PORTC)
- Modify: `avr-firmware/Makefile` (targets `all`, `size`, `flash`, `fuses`, `readfuses`)

**Interfaces:**
- Consumes: `proto_handle`, `struct dds_ops` (Task 1).
- Produces:
  - `link.h`: `uint8_t link_receive(uint8_t *buf, uint8_t max);` returns the frame length, or 0 on timeout/abort
    (incrementing `link_errors`), and `void link_send(const uint8_t *rep, uint8_t n);`.
    Call `link_receive` only after the attention is seen.
  - `dds_loops.h`: `signalOut`, `signalWithSyncOut`, `randomSignalOut`, copied from avr_dds_20 `main.c` 1701–1880
    with `[cond] "I"(_SFR_IO_ADDR(PINB))` and bit 7 in every `sbis`.
  - `wavetables.h`: `extern const uint8_t * const WAVES[7] PROGMEM;` order: 0 sine, 1 square, 2 triangle, 3 sawtooth,
    4 reverse sawtooth, 5 ECG, 6 noise (noise selects `randomSignalOut`).
  - `hs.h`: `void hs_set(uint8_t cs, uint16_t ocr);` Timer1 CTC with OC1A toggle on PD5; cs 0 = off and PD5 low.
    This gives `f = 16e6 / (2·N·(ocr+1))`, N = {1, 8, 64, 256, 1024} for cs 1–5.
  - `x9c.h`: `void x9c_step(uint8_t pot, uint8_t dir, uint8_t count);`

- [ ] **Step 1: Build check (red).** `make -C avr-firmware all` fails until the files exist.
- [ ] **Step 2: Implement** the pieces:
  - **Init:** DDRA = 0xFF; PB6 output low (MISO idle); PB5/PB7 inputs without pull-ups.
    PD2–PD4 output low (X9C idle). PD0, PD1 inputs with pull-up.
    No interrupts enabled. The LCD shows `CYD-DDS v0.1` / `waiting for CYD`.
  - **Main loop:** if PB7 is high, handle a transaction, else idle. While running, call the selected loop. When it
    returns (PB7 went high), handle the transaction, then re-enter the loop if still running. 256-byte RAM buffer
    aligned to 256, `.noinit`, as in avr_dds_20.
  - **Link slave:** after attention, raise MISO. When SCK falls, drop MISO (busy). Receive bytes, sampling MOSI on
    SCK rising. Check the frame (sync byte, then len), then `proto_handle`. Raise MISO (= bit 7 of the 0xA5 reply sync)
    and shift the reply, changing MISO after each falling edge. End with MISO low. Every wait on an SCK edge has a
    2 ms loop-count timeout, after which it aborts.
  - **X9C step:** set U/D (dir 1 = release to pull-up, dir 0 = drive low), wait 10 µs. Per step: release INC, 10 µs,
    drive low, 10 µs. Finally drive U/D low.
  - **RUN mode 1** (sync) uses `signalWithSyncOut` and turns `hs_set` off first.
  - **STOP:** PORTA = idle value.
  - **SET_DAC:** PORTA = value while stopped; refused (status 4) while running.
- [ ] **Step 3: Build.** `make -C avr-firmware all size` → no warnings with `-Wall`, flash < 16 KB, `.data + .bss` < 900 bytes.
- [ ] **Step 4: Check the loops in the listing.** In `avr-firmware/build/main.lst`, each output loop body contains
  `sbis 0x16, 7`, and the plain loop is 10 cycles per the comments.
- [ ] **Step 5: Commit.** `git commit -m "avr: firmware with link slave, HS, X9C stepping"`

### Task 3: AVR flashing targets (no flashing yet)

**Files:** Modify `avr-firmware/Makefile`.

- [ ] **Step 1: Add the targets.**
  - `flash`: `avrdude -p m16 -c usbasp -U flash:w:build/main.hex:i`
  - `fuses`: `-U lfuse:w:0x3F:m -U hfuse:w:0xC9:m`
  - `readfuses`
  - `flash` and `fuses` must refuse unless `CONFIRM=erase-stock` is given, printing
    `This erases the locked stock firmware permanently. Re-run with CONFIRM=erase-stock.`
- [ ] **Step 2: Verify the guard.** `make -C avr-firmware flash` → prints the warning and exits 1 without running avrdude.
- [ ] **Step 3: Commit.** `git commit -m "avr: guarded flash/fuse targets"`

### Task 4: CYD pass-through firmware

**Files:**
- Create: `cyd-firmware/platformio.ini` (`[env:cyd]` esp32dev/arduino, `upload_speed = 115200`,
  `monitor_speed = 115200`, TFT_eSPI build flags below; `[env:native]` platform native, `test_framework = unity`)
- Create: `cyd-firmware/lib/proto/proto.h/.cpp`, `cyd-firmware/lib/pots/pots.h/.cpp`, `cyd-firmware/src/link.h/.cpp`,
  `cyd-firmware/src/main.cpp`
- Test: `cyd-firmware/test/test_proto/test_main.cpp`, `cyd-firmware/test/test_pots/test_main.cpp`

TFT_eSPI flags (the common ESP32-2432S028R setup): `USER_SETUP_LOADED=1`, `ILI9341_2_DRIVER=1`, `TFT_WIDTH=240`,
`TFT_HEIGHT=320`, `TFT_MISO=12`, `TFT_MOSI=13`, `TFT_SCLK=14`, `TFT_CS=15`, `TFT_DC=2`, `TFT_RST=-1`, `TFT_BL=21`,
`TFT_BACKLIGHT_ON=HIGH`, `USE_HSPI_PORT=1`, `SPI_FREQUENCY=55000000`, `LOAD_GLCD=1`. If the screen is garbled or the
colours are inverted, switch to `ST7789_DRIVER` and note it in `docs/decisions.md`.

**Interfaces:**
- Consumes: frame format and codes (Global Constraints).
- Produces:
  - `proto.h`:
    - `uint8_t crc8(const uint8_t*, size_t);`
    - `size_t build_request(uint8_t cmd, const uint8_t *payload, size_t n, uint8_t *out);` returns 0 if n > 65.
    - `struct Reply { uint8_t status; uint8_t len; uint8_t payload[65]; };`
    - `enum ReplyErr { REPLY_OK, REPLY_BAD_SYNC, REPLY_BAD_LEN, REPLY_BAD_CRC };`
    - `ReplyErr parse_reply(const uint8_t *buf, size_t n, Reply *r);`
    - `bool hex_decode(const char *s, uint8_t *out, size_t max, size_t *n);` and `void hex_encode(const uint8_t*, size_t, char *out);`
  - `link.h`: `enum LinkErr { LINK_OK, LINK_NO_ACK, LINK_NO_REPLY, LINK_BAD_REPLY };`
    `LinkErr link_transact(uint8_t cmd, const uint8_t *payload, size_t n, Reply *r);` with a 1 ms ack timeout and a
    100 ms reply timeout. It retries up to 3 times on NO_ACK/BAD_REPLY, **except POT_STEP, which is never retried.**
  - `pots.h`:
    - `class Pots { public: explicit Pots(LinkFn fn); bool set(int pot, int pos); bool home(int pot); int pos(int pot) const; };`
    - `LinkFn` is `std::function<LinkErr(uint8_t,const uint8_t*,size_t,Reply*)>`. `pos()` returns −1 when unknown.
- **USB text protocol:**
  - `PING` → `OK DDS proto=<p> fw=<maj>.<min>`
  - `LINK <hex cmd+payload>` → `OK <status hex> <payload hex>` (empty payload: `OK 00 -`) or `ERR <NO_ACK|NO_REPLY|BAD_REPLY>`
  - `POT A|O <0..99>` → `OK` | `ERR ...`
  - `POTHOME` → `OK`
  - `INFO` → `OK CYD-DDS 0.1 <link errors>`
  - anything else → `ERR BAD_COMMAND`, `ERR BAD_HEX` or `ERR TOO_LONG` (lines over 300 characters)

- [ ] **Step 1: Write the failing native tests.**
  - `test_proto`:
    - crc8 check value 0xF4
    - `build_request(0x02, {78 56 34 12})` → `A5 02 04 78 56 34 12 <crc>`
    - parse_reply detects a bad sync, a len over 65 and a bad CRC
    - hex_decode rejects `"0G"`, `"ABC"` and `""`
  - `test_pots`, with a fake LinkFn that records POT_STEP payloads:
    - The first `set(0, 40)` sends POT_STEP down 100 (`00 00 64`), then up 40 (`00 01 28`).
    - `set(0, 30)` afterwards sends down 10 only.
    - If the fake returns NO_REPLY on a step, `pos(0) == -1`, the call returns false, and the next `set(0, 5)`
      re-homes first.
    - Steps larger than 127 are split into ≤ 127 chunks.
    - The fake sees at most one call per step chunk, so there are no retries of POT_STEP.
- [ ] **Step 2: Run and see them fail.** `cd cyd-firmware && ~/.platformio/penv/bin/pio test -e native` → FAILED (missing sources).
- [ ] **Step 3: Implement** proto, pots, link and main.
  - **Link:** GPIO22/27 outputs, initially low; GPIO35 input. `ets_delay_us(5)` per half-bit. Interrupts masked per
    byte only (`portDISABLE_INTERRUPTS`/`portENABLE_INTERRUPTS`).
  - **Main:** reads serial lines and dispatches. The screen shows `CYD-DDS 0.1`, the link state (`AVR v0.1` or
    `no AVR`, from a PING at boot and every 5 s while idle) and the last command and result.
- [ ] **Step 4: Run.** `pio test -e native` → all PASSED. `pio run -e cyd` → SUCCESS.
- [ ] **Step 5: Commit.** `git commit -m "cyd: pass-through firmware with link master and pot tracking"`

### Task 5: Bench harness library

**Files:**
- Create: `bench/ddsmath.py`, `bench/dds.py`, `bench/rigol.py`, `bench/runlog.py`, `bench/conftest.py`
- Test: `bench/tests/test_ddsmath.py`, `bench/tests/test_dds.py`, `bench/tests/test_rigol.py`, `bench/tests/test_runlog.py`
- Modify: `.venv` (`pip install pytest`); add `bench/requirements.txt` (pinned versions from `pip freeze`)

**Interfaces:**
- `ddsmath.py`:
  - `freq_to_inc(hz: float, cycles: int = 10) -> int` raises `ValueError` outside (0, 250000].
  - `inc_to_freq(inc: int, cycles: int = 10) -> float`
  - `hs_settings(hz: float) -> tuple` returns `(cs, ocr, actual_hz)`, choosing the smallest prescaler with ocr ≤ 65535,
    and raises `ValueError` if out of range.
- `dds.py`: `class DDS(port: str, serial_factory=None)`. The factory lets tests pass a fake. Methods:
  - `ping() -> str`
  - `link(cmd: int, payload: bytes = b"") -> tuple` returns `(status, payload)`; raises `LinkError` on `ERR`
  - `set_freq(hz, sync=False)`, `wave(i)`, `run(sync=False)`, `stop(idle=128)`, `set_dac(v)`, `set_hs(hz)`,
    `lcd(row, text)`, `status() -> dict`
  - `pot(which: str, pos: int)`, `pothome()`
- `rigol.py`: `class Rigol(resource: str = None, inst=None, pace_s=0.1, retries=3)`. With `inst`, tests can inject a
  fake. With `resource=None`, it uses the first resource starting `USB0::6833::1416`. Methods:
  - `query(cmd) -> str` paced and retried; reopens the session after 2 consecutive timeouts
  - `measure(item: str, ch: int) -> float` with items `FREQ`, `VPP`, `VMAX`, `VMIN`, `VAV`. Rejects ≥ 9.9e37, `****`
    and non-numbers. Reads twice; the two must agree within 2 %, else it retries. Raises `ScopeReadError` after
    `retries` attempts.
  - `setup(ch, vdiv, tdiv, offset=0.0, avg=16)`
  - `fit(ch, expected_vpp, freq_hz)` picks vdiv/tdiv so the signal spans about 6 divisions and 2–5 periods
  - `capture(ch) -> numpy.ndarray` of volts, using `:WAV:POIN:MODE NOR` and `:WAV:DATA? CHAN<n>`. Skip the
    `#8xxxxxxxx` header, then `volts = ((255 - raw) - 130 - offset/vdiv*25) / 25 * vdiv`, checked against a known
    DC level in Task 6.
- `runlog.py`: `class RunLog(path: str)` with `done(key: str) -> bool`, `record(key: str, data: dict)` (appends one
  JSON line and flushes), `points() -> list`, `skip(key, reason)`. It tolerates a truncated last line.

- [ ] **Step 1: Write the failing tests.**
  - `test_ddsmath`:
    - `freq_to_inc(1000) == round(1000*10*2**32/16e6)`
    - `inc_to_freq(freq_to_inc(12345.678))` within 0.001 Hz of the request
    - `freq_to_inc(0)` and `freq_to_inc(250001)` raise
    - `hs_settings(1000) == (1, 7999, 1000.0)`, and `hs_settings(100)` → `cs == 2` (N = 8, ocr 9999)
  - `test_dds`: a fake serial answering `OK 00 -` → `set_freq(1000)` writes `LINK 02<inc LE hex>\n`; `ERR NO_ACK` → `LinkError`.
  - `test_rigol`, with a fake inst:
    - `"9.9E37"` then `"1.000e3"` twice → 1000.0
    - always `"****"` → `ScopeReadError` after 3 attempts
    - `"1.0"` then `"1.5"` (disagree) → retried
    - a timeout exception twice → session reopened
    - capture converts a synthetic block with vdiv 1, offset 0 and raw 125 to 0.0 V (and raw 100 to 1.0 V)
  - `test_runlog`: write 3 points, append a half line, reopen → `done` is true for those 3, `points()` has length 3,
    recording the 4th works.
- [ ] **Step 2: Run and see them fail.** `.venv/bin/python -m pytest bench -q` → errors (modules missing).
- [ ] **Step 3: Implement** the four modules.
- [ ] **Step 4: Run.** `.venv/bin/python -m pytest bench -q` → all passed.
- [ ] **Step 5: Commit.** `git commit -m "bench: scope driver, DDS client, resumable run log"`

### Task 6: Bring-up on hardware and the phase 1 test runs (owner present for steps 1–3)

**Files:**
- Create: `bench/phase1_soak.py`, `bench/phase1_freq.py`, `bench/phase1_shape.py`, `bench/report.py`
- Create: `docs/bringup-phase1.md` (what was done and measured)

Each script takes `--run <name>`, resumes via RunLog, and ends by writing `bench/runs/<name>/report.md` and `points.csv`.

- [ ] **Step 1: Owner approval, then flash.** Ask the owner for approval to erase and flash. Then run
  `make -C avr-firmware flash fuses CONFIRM=erase-stock` and `make readfuses` → lfuse 0x3F, hfuse 0xC9. The LCD
  shows `CYD-DDS v0.1`.
- [ ] **Step 2: Flash the CYD and wire the cable.** `pio run -e cyd -t upload --upload-port /dev/cu.usbserial-210`.
  The owner wires the cable per the spec (SCK 22 + 10 kΩ pull-down, MOSI 27, MISO via 10k/20k to 35, GND) and
  unplugs the USBasp. Then `PING` on serial → `OK DDS proto=1 fw=0.1`.
- [ ] **Step 3: Probes.** The owner connects scope CH1 to the DAC node (the ladder-side end of R18/R20) and CH2 to the
  HS BNC. Check: `wave 0`, `set_freq(1000)`, `run()` → CH1 frequency 1000 Hz ± 0.5 %, Vpp ≈ 5 V.
  `stop(255)`/`stop(0)` → CH1 DC levels; use them to confirm the capture conversion.
- [ ] **Step 4: Soak (unattended, overnight).** `phase1_soak.py`: 10 000 cycles of PING, SET_INC (random valid),
  RUN, STATUS (checks the inc read back). Every 500 cycles, an abort test: send the attention and 3 bytes, wait 5 ms,
  then PING. It must succeed, and STATUS must show running unchanged.
  Pass: 0 failures after retries, retry rate < 0.1 %. If it fails, record it and propose the 74AHCT125.
- [ ] **Step 5: Frequency accuracy (unattended).** `phase1_freq.py`: 40 log-spaced points, 1 Hz to 250 kHz, on CH1
  (sine) and on CH2 HS (`hs_settings`). Record the measured and expected frequency; the report gives the error in ppm
  and the median crystal offset.
- [ ] **Step 6: Waveform shape (unattended).** `phase1_shape.py`: for each wave 0–5 at 100 Hz and 10 kHz, capture CH1,
  resample one period and normalise. Report the RMS difference from the table (sine < 2 % at 100 Hz).
- [ ] **Step 7: Write up.** `docs/bringup-phase1.md` with the results and links to the run reports. Commit everything
  except `bench/runs/` (gitignored).
