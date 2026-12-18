# Phase 5b bring-up: updates (2026-12-18)

Branch `phase5b-updates`, built on `phase5a-web-ui`. Plan: `docs/superpowers/plans/2026-12-18-phase5b-updates.md`.

## What was checked overnight

USB only, and nothing was written to the ATmega16. The DDS board seemed to be unpowered (the AVR didn't answer),
which the CYD's update and rollback checks don't need.

| Check | Result |
|---|---|
| Host tests, CYD `lib/*` | 87/87. These include the manifest parser against hostile input, version order, download length and hash checks, the heap check, the update commands, and the AVR updater run against the real bootloader code: lost replies, a lost BOOT_RUN reply, a silent AVR, no bootloader, an image filling the trailer page. |
| Host tests, AVR | Protocol, and the bootloader: CRC, a full write, retried and skipped chunks, an interrupted write leaving the application invalid, bad trailers, bad frames. |
| Bench, release and web tests | 59 bench, 13 scripts, 7 web. |
| Firmware build | CYD: flash 1.75 MB of 1.875 MB (89%), with HTTPS. |
| AVR build | Application `main.bin` 4296 bytes (max 14272); bootloader 1810 of 2048 bytes at 0x3800; no warnings. (Overnight the toolchain seemed to hang: it was waiting on a permission prompt.) |
| `bench/update_check.py` (run `upd4`) | 7/8, then the reworked refused-files check alone: pass. **Install** of a test image (0.5.0-ota, 1.73 MB) over USB in 3.5 min. **Boot:** into the other slot, marked VALID by the health check within seconds. **Aborted install** halfway, then a restart: still the test image. **Refused files:** a wrong SHA-256 and a cut-off image refused at END (-224); random bytes refused at the first block or at END; the running slot untouched. **Forced rollback** (`DIAG:OTA:FAILNEXT`): booted PENDING, failed its check, and the CYD went back to the test image by itself. **Back to normal:** installed and VALID. |
| On the CYD after the final flash | Heap 98 KB free, largest block 53 KB (HTTPS needs 40 KB). Phase 5a had 115 KB free; 5 KB of the difference is static RAM, the rest is worth a look later. `SYST:UPD:INST AVR` with no check answers -221; an AVR USB update begins and aborts cleanly. |

## Owner's check list

1. **The GitHub repository** is `halucinatedhex/OpenDDS`, public, with release v0.5.0 (done 2026-12-18).
2. **Install the AVR bootloader** with the USBasp ([install.md](install.md)): approval needed, as for any write
   to the ATmega16. Afterwards the LCD shows `CYD-DDS v0.2`.
3. **Then an AVR update over USB:** `.venv/bin/python bench/avr_update.py`. It should end with `0,"No error"`
   and `DIAG:PING?` showing `1,0,2`. Pull the CYD's USB halfway through once: after it restarts, the CYD shows
   AVR 0.0, and running the script again finishes the job.
4. **On a network with internet:** Check now on the CYD (now running 0.5.0) says it's up to date. With a developer manifest
   (developer guide, "Updates and releases"), Check now offers the update, and Install installs it and restarts.
5. **The next release** (for example 0.5.1): Check now offers it, and Install downloads it over HTTPS and restarts.

## On the bench, 2026-12-18 morning (owner present)

| Check | Result |
|---|---|
| AVR build | `main.bin` 4296 bytes; bootloader 1810 of 2048 bytes. |
| Bootloader install (owner-approved) | One 16 KB image written and verified; fuses now lfuse 0x3F, hfuse 0xC8, lock 0xFF. After reconnecting the CYD: `DIAG:PING?` 1,0,2, output on/off works, no errors, 200 pings without a failure. |
| AVR update over USB (`bench/avr_update.py`, owner-approved) | `0,"No error"`, "The waveform chip is updated.", AVR 0.2 afterwards, the instrument works. |
| Heap after it | Largest block 45 KB (53 KB after a restart): short of what HTTPS needs. Fixed: the CYD now restarts 2 s after a successful AVR update; rerun: restarted, AVR 0.2, largest block 53 KB. |
| Cut-off AVR update (ENTER_BOOT, then BOOT_ERASE through `DIAG:LINK?`) | BOOT_INFO went from valid (length 4296, CRC 0xE501) to invalid; the bootloader stayed; the CYD's automatic BOOT_RUN was refused and it showed AVR 0.0, also after its own restart. `bench/avr_update.py` then finished the job: AVR 0.2, output works, no errors. |
| Repository and release | `halucinatedhex/OpenDDS` (public), CI green. Tag v0.5.0: the release workflow built and attached everything, manifest last. The manifest at `releases/latest/download/cyd-dds-release.json` lists three files; each downloaded file matches its size and SHA-256, and the CYD's parser accepts it (native test `test_real_release_manifest`). |
| Released image on the CYD | The CI-built `cyd-update.bin` installed over USB: booted 0.5.0 in the other slot, VALID, AVR 0.2, heap 98 KB / 53 KB. |

