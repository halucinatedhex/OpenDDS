# Phase 5b: updates, CI and the AVR bootloader, implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The CYD can check GitHub for a newer release and install it (CYD and AVR) on the owner's command,
rolling back a CYD image that doesn't come up healthy. CI builds and tests everything and makes releases. The
AVR bootloader is written and host-tested, ready for its one bench visit.

**Architecture:**
- **Updater:** host-tested `lib/update` (manifest, versions, URLs, a download checker with SHA-256), plus
  `src/updater.cpp` (HTTPS check and install with the IDF certificate bundle into the other OTA slot, a TLS
  reserve taken at boot, and a rollback health check).
- **Serial path:** a serial update (`SYST:UPD:LOC:*`) feeds the same install code over USB. It is a recovery path,
  and it lets the bench test a full OTA and rollback cycle without a network.
- **AVR bootloader:** `bootproto.c` (pure C, host-tested), a small AVR `boot.c` at 0x3800, and on the CYD a
  host-tested `lib/avrupd` client. The host test runs the client against the real `bootproto.c`.

**Tech Stack:** C++17/Arduino core 3.x (esp_https_ota is not used: `HTTPClient` + `Update`/esp_ota with the
bundle), Unity, avr-gcc (PlatformIO toolchain-atmelavr), Python 3.9 pytest, GitHub Actions YAML.

**Spec:** `docs/superpowers/specs/2026-12-17-phases3-5-design.md` sections 8, 9, 11, 13 (and 10).

## Global Constraints

- **Never without the owner:**
  - writing to the ATmega16 (flash, fuses, bootloader, hfuse 0xC8);
  - creating or pushing the GitHub repo;
  - running the workflows.
  The bootloader is built and size-checked only.
- **Manifest:** `cyd-dds-release.json`, format 1:
  `{"format":1,"version":"x.y.z[-rcN]","tag":"vx.y.z…","date":"YYYY-MM-DD","notes":"<url>","avr_version":"M.m","files":[{"name","size","sha256","part"}]}`.
  - Parts: `cyd` (`cyd-update.bin`) and `avr` (`avr-firmware.bin`). Other parts are ignored.
  - At most 4096 bytes. File names match `^[A-Za-z0-9._-]+$` (not `.`/`..`).
  - Limits: cyd size ≤ 0x1E0000 (an OTA slot), avr size ≤ 14336 − 64.
- **Where:**
  - Default manifest: `https://github.com/<repo>/releases/latest/download/cyd-dds-release.json`. Files come from
    `https://github.com/<repo>/releases/download/<tag>/<name>`.
  - `<repo>` is a build flag, `CYD_REPO`. Until the owner names the repo, it is empty and Check now says
    "No update source set: the GitHub repository isn't decided yet. A developer manifest URL can be set."
  - Developer manifest URL: http or https. Files come from the manifest's own directory. Stored in NVS
    `upd/url`.
- **Versions:** `x.y.z` or `x.y.z-rcN`. A release is newer than its rcs; rcs compare by number. Anything
  unreadable is never newer.
- **When:** only on Check now (touch, web, SCPI). Never at boot, on a timer or when Wi-Fi connects. Nothing
  installs until Update is pressed. The AVR update is offered only when the manifest's `avr_version` differs from
  PING, as a separate button after the CYD.
- **Rollback:** a new image boots pending-verify (`verifyRollbackLater()` returns true). Within 60 s the health
  check must pass:
  - the AVR answers PING or reports absent cleanly;
  - `ui_begin` finished;
  - the web server is listening.

  Then `esp_ota_mark_app_valid_cancel_rollback()`. Otherwise `esp_ota_mark_app_invalid_rollback_and_reboot()`.
  `DIAG:OTA:FAILNEXT` (an NVS flag, cleared once read) makes the next pending-verify boot fail its check, so the
  bench can force a rollback.
- **TLS reserve:** 48 KB allocated at boot, freed just before a check or install, and taken again after.
- **AVR bootloader:**
  - **Layout:** at byte 0x3800 (2 KB). The app area is 0x0000–0x37FF (14336 bytes). The trailer is the last
    4 bytes: `len u16 LE, crc16 u16 LE`. CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF); "123456789" gives
    0x29B1.
  - **Starting the app:** after any reset, the app starts if `len ≤ 14332`, the CRC matches, SCK (PB7) is low,
    and EEPROM[511] ≠ 0xB0. EEPROM[511] = 0xB0 is the app's "stay in boot" request; the bootloader clears it.
  - **Commands:**

    | Command | Code | Payload | Reply |
    |---|---|---|---|
    | `BOOT_INFO` | 0x20 | | `[boot_ver=1, page=128, app_max u16 LE, app_valid, len u16, crc u16]` |
    | `BOOT_ERASE` | 0x21 | | Erases the trailer page only. |
    | `BOOT_WRITE` | 0x22 | `[chunk, 64 bytes]`: chunk = next accepted; next−1 acked unchanged (a retry); else BAD_ARG | Programs the page when its odd half arrives. |
    | `BOOT_CRC` | 0x23 | `[len u16]` | `[crc u16]` over flash[0..len) |
    | `BOOT_RUN` | 0x24 | | OK and then starts the app if the trailer is valid, else BAD_ARG. |

    The trailer is written by the CYD as chunk 223. The app's `ENTER_BOOT` is 0x0C: it writes EEPROM[511] =
    0xB0, replies OK, then resets by watchdog. The AVR app becomes 0.2.
- **CI** (`.github/workflows/ci.yml`, `release.yml`):
  - **Every push:** AVR host tests and build, CYD native tests and build, bench and web pytest.
  - **Tag `v*`:** everything is built. `scripts/check_versions.py` must agree with the tag. The release is created
    from `docs/releases/<version>.md`, the files are attached, and the manifest is generated by
    `scripts/release_manifest.py` and attached last.

## Review Focus

1. **A manifest from a hostile or broken server:** oversize, deep nesting, a huge `size`, a bad SHA string, a name
   with `/` or `..`, a `notes` URL with quotes. It must be refused, or the file left out, never crashing or
   overflowing. Task 1 tests.
2. **A download that is longer than the manifest says, shorter, or has the wrong hash.** It must never be marked
   bootable. Task 1 (the checker) and Task 2 (the local path) test it on hardware.
3. **Power loss or reset mid-install:**
   - **CYD:** the other slot is never set bootable until it is verified.
   - **AVR:** the trailer is erased first, so the bootloader stays in place.
   - Tests: Task 2 hardware (abort halfway, then the device still runs the old image); Task 4 host (an
     interrupted write leaves the app invalid; a retried chunk is idempotent).
4. **A new image that crashes or hangs early.** It must roll back by itself. Task 2 hardware, with `FAILNEXT`.
5. **The heap after an update check fails.** The TLS reserve must be taken back so a second check can run.
   Task 2: check twice with no network, and the heap's largest block is unchanged.

---

### Task 1: `lib/update`: manifest, versions, URLs, download checker

**Files:** create `cyd-firmware/lib/update/{update.h,update.cpp,sha256.h,sha256.cpp}` and
`test/test_update/test_main.cpp`.

**Interfaces (namespace `upd`):**
```cpp
struct File { bool ok; std::string name, sha256; uint32_t size; };
struct Manifest { std::string version, tag, date, notes, avr_version; File cyd, avr; };
bool parse(const std::string &json, Manifest *m, std::string *why);
bool name_ok(const std::string &s);
struct Ver { unsigned x, y, z; bool pre; unsigned rc; };
bool ver(const std::string &s, Ver *v);          // optional leading 'v'
int  ver_cmp(const Ver &a, const Ver &b);
bool newer(const std::string &latest, const std::string &ours);   // ours may carry "-dev": x.y.z-dev counts as a pre-release below x.y.z, above x.y.z-rcN? -> ruled: -dev == pre, rc 0
bool url_ok(const std::string &u);               // "" or http(s)://, printable, no quotes/space/<>, <= 200
std::string manifest_url(const std::string &dev_url, const std::string &repo);   // "" if neither
bool file_url(const std::string &manifest_url, const std::string &repo, const std::string &tag,
              const std::string &name, std::string *out);
struct Offer { bool cyd, avr; };
Offer offer(const Manifest &m, const std::string &cyd_ver, const std::string &avr_ver);
class Download { public: void begin(const File &f); bool length_ok(long content_length, std::string *why);
                 bool feed(const uint8_t *b, size_t n); bool end(std::string *why); uint32_t got() const; };
```

- [ ] **Step 1: Write the failing tests:**
  - SHA-256: "abc" and "" (FIPS vectors).
  - A good manifest parses: both files OK; unknown keys ignored; a `cyd-full` part ignored.
  - Refusals:
    - not JSON;
    - format 2;
    - a missing version;
    - over 4096 bytes;
    - nesting deeper than 4;
    - for a file: a bad name (`../x`, `a/b`, `.`), size 0, an oversize file, a sha of 63 characters or not hex.
      The file is left out and the rest still parses.
  - Versions:
    - 0.5.0 > 0.4.9;
    - 0.5.0 > 0.5.0-rc3 > 0.5.0-rc2;
    - `v0.5.0` parses;
    - `0.5` and `x.y.z` are unreadable, so `newer` is false;
    - 0.5.0 is newer than 0.5.0-dev.
  - URLs:
    - `url_ok` refusals;
    - `file_url` for the default repo and for a developer manifest (`http://192.168.1.2:8000/rel/m.json`
      gives `http://192.168.1.2:8000/rel/<name>`);
    - `manifest_url` with no repo and no developer URL gives "".
  - `offer`:
    - the CYD is offered only when newer and its file is OK;
    - the AVR is offered when `avr_version` differs and its file is OK;
    - the AVR is not offered when the AVR isn't answering (avr_ver "").
  - Download:
    - exact size and hash: `end` true;
    - one byte more: `feed` false;
    - one short or a wrong hash: `end` false, with words;
    - a Content-Length that differs: `length_ok` false; -1 is OK.
- [ ] **Step 2: Run** `pio test -e native -f test_update`. Expected: FAIL. Then implement. Expected after:
  PASS, with the whole suite green.
- [ ] **Step 3: Commit** `cyd: update library (manifest, versions, URLs, download check)`.

### Task 2: The updater on the CYD (check, install, rollback, serial path, UI)

**Files:**
- Create `cyd-firmware/src/updater.{h,cpp}`.
- Modify `src/main.cpp`, `lib/commands` (registration via a hook struct, tested), `src/ui/pages.cpp` (Updates
  row), `web/index.html` and `web/js/app.js` (the Updates group), the web tests, `platformio.ini`
  (`-DCYD_REPO=\"\"`), and `bench/` (`update_check.py`).

**SCPI** (the hooks are in `UpdInfo`, given to `register_commands`):
- `SYSTem:UPDate:CHECk`: starts a check (async in loop; the phase is in `STAT?`).
- `SYSTem:UPDate:STATe?`: `"<phase>","<words>"`. The phase is one of IDLE, CHECKING, UPTODATE, AVAILABLE,
  INSTALLING, FAILED, DONE.
- `SYSTem:UPDate:LATest?`: `"<version>","<avr_version>",<cyd 0|1>,<avr 0|1>`.
- `SYSTem:UPDate:INSTall CYD|AVR`
- `SYSTem:UPDate:URL "<url>"` and `:URL?`
- `SYSTem:UPDate:LOCal:BEGin <size>,"<sha256>"`, `:LOCal:DATA <block>` (≤ 1024 bytes), `:LOCal:END` (verifies,
  sets the boot partition) and `:LOCal:ABORt`.
- `SYSTem:REBoot`
- `DIAG:OTA?`: `<running label>,<state PENDING|VALID|…>,<health s left or -1>`.
- `DIAG:OTA:FAILNEXT`

- [ ] **Step 1: Write the failing test.** `test_commands` covers the update commands: routing to the hooks, `-113`
  without hooks, a URL refused by `url_ok` (`-224`), `LOC:DATA` refusing a non-block (`-104`). Run it and see
  it fail, then implement the registrations.
- [ ] **Step 2: Implement `updater.cpp`:**
  - the TLS reserve;
  - the check: HTTPClient with `setCACertBundle`, follow redirects, a 4 KB cap, `upd::parse`;
  - the install: stream into `esp_ota_begin`/`write`/`end` through `upd::Download`, `esp_ota_set_boot_partition`
    only after `end` is true, then reboot;
  - the AVR install: download into RAM, hash-check, then `avrupd` (Task 4; until then "AVR updates need the
    bootloader");
  - the local path, sharing the install core;
  - the health check in `updater_tick` and `verifyRollbackLater`.
  - UI: the touch Updates row gets Check now, with the status text and an Update button when one is offered.
    The web drawer's Updates group gets the same, plus the developer URL field. Web tests stay green.
- [ ] **Step 3: Build and flash, then check on the bench** (`bench/update_check.py --run upd1`; `.venv/bin/python
  -m pytest bench` covers its pure parts):
  1. `DIAG:OTA?` reads VALID after boot.
  2. Check with no network: FAILED, with words. Check again: the heap's largest block is unchanged (±1 KB).
  3. A local update with the same firmware, with `CYD_VERSION` bumped by `-DCYD_VERSION_SUFFIX` to make it
     visible:
     - after the reboot, `DIAG:OTA?` reads PENDING, then VALID within 60 s;
     - `*IDN?` shows the new version, and the running slot changed.
  4. A local update cut off halfway (ABOR), then a reset: the old image still runs.
  5. A local update with a wrong SHA: END refuses it.
  6. `FAILNEXT`, then a local update: it boots PENDING, fails its check, and rolls back to the old slot.
     `*IDN?` shows the old version.
- [ ] **Step 4: Commit** `cyd: updater (check, install, rollback, serial update) with touch and web controls`.

### Task 3: CI and the release scripts

**Files:** create `.github/workflows/ci.yml`, `.github/workflows/release.yml`, `scripts/check_versions.py`,
`scripts/release_manifest.py`, `scripts/test_release.py`, and `docs/releases/0.5.0.md`.

**Interfaces:**
- `check_versions.versions(root) -> dict`, from `version.h` (CYD) and `proto.h` FW_MAJOR/MINOR (AVR).
- `check_versions.main(["--tag","v0.5.0"])` exits 0 when the CYD version equals the tag without its `v`.
- `release_manifest.build(version, tag, date, notes_url, avr_version, files: list[(path, part)]) -> dict`.

- [ ] **Step 1: Write the failing tests (pytest):**
  - versions are read from the real files;
  - a tag mismatch exits non-zero;
  - the manifest has format 1, and each file's sha256 and size match;
  - a part other than cyd or avr is listed but marked;
  - the JSON round-trips;
  - the size is under 4096;
  - the workflows parse as YAML (if PyYAML is present, else skip) and name every job in the spec.
- [ ] **Step 2: Implement.** Run `.venv/bin/python -m pytest scripts`. Expected: PASS.
- [ ] **Step 3: Commit** `ci: build/test workflow and release workflow with manifest (not pushed)`.

### Task 4: The AVR bootloader, ENTER_BOOT, and the CYD's AVR updater

**Files:**
- Create `avr-firmware/src/boot/{bootproto.h,bootproto.c,boot.c,crc16.h,crc16.c}` and
  `avr-firmware/test/test_boot.c`.
- Modify `avr-firmware/Makefile` (`boot`, `boot-size`, `test` runs both suites), `src/main.c` and `src/proto.*`
  (`ENTER_BOOT`, FW 0.2), and `test/test_proto.c`.
- Create `cyd-firmware/lib/avrupd/{avrupd.h,avrupd.cpp}` and `test/test_avrupd/test_main.cpp`.

**Interfaces:**
- `bootproto.c`: `uint8_t boot_handle(const uint8_t *req, uint8_t n, uint8_t *rep, const struct boot_flash *f);`,
  with `struct boot_flash { void (*page_write)(uint16_t page, const uint8_t *data128); uint8_t (*read)(uint16_t addr); }`,
  plus `bool boot_app_valid(const struct boot_flash *f)` and `uint16_t crc16(const uint8_t *, uint16_t, uint16_t init)`.
- `avrupd::run(const uint8_t *img, size_t n, LinkFn link, std::function<void(int pct)> progress, std::string *why) -> bool`.

- [ ] **Step 1: Write the failing tests:**
  - `test_boot.c` (host):
    - the CRC vector;
    - INFO on blank flash (`app_valid` 0);
    - ERASE then a full write of a 4 KB image plus the trailer chunk, after which CRC and `app_valid` hold;
    - a retried chunk is acked and changes nothing;
    - a skipped chunk gives BAD_ARG;
    - chunk 224 or more gives BAD_ARG;
    - BOOT_RUN with a bad trailer gives BAD_ARG;
    - an interrupted write (stop at chunk 30) leaves `app_valid` 0;
    - a page is programmed only when its second half arrives.
  - `test_proto.c`: ENTER_BOOT calls `ops->enter_boot` and replies OK.
  - `test_avrupd` (native): `run` against an in-memory link that wraps `bootproto.c`. Cases:
    - success, with the image read back equal;
    - a link failure on chunk 10 then retried (idempotent);
    - a link that never answers, with words;
    - an image over 14272 bytes, refused before anything is sent.
- [ ] **Step 2: Run** `make -C avr-firmware test` and `pio test -e native -f test_avrupd`. Expected: FAIL. Then
  implement.
- [ ] **Step 3: Build:**
  - `make -C avr-firmware all boot boot-size`. Expected: the bootloader is ≤ 2048 bytes and placed at 0x3800;
    the app is still ≤ 14332.
  - Do **not** flash.
  - Commit `avr: bootloader (host-tested, not installed), ENTER_BOOT, v0.2; cyd: AVR updater`.

### Task 5: Docs

- [ ] Create `docs/install.md`: the first install with esptool, wiring, Wi-Fi, installing the AVR bootloader (the
  owner's bench step, with the exact avrdude lines), and recovery.
- [ ] Update:
  - `docs/user-guide.md`: Updates;
  - `docs/scpi.md`: the update commands and `DIAG:OTA`;
  - `docs/developer-guide.md`: making a release, and the serial update.
- [ ] Create `docs/calibration.md` (a stub) and `docs/bringup-phase5b.md`.
- [ ] Commit `docs: install guide, updates, releases`.
