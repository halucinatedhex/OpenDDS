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
| **AVR build: not checked** | avr-gcc hung at start-up on this Mac (every x86 binary of the PlatformIO AVR toolchain hangs at exec; Rosetta itself works). The bootloader's 2 KB fit and the application build are unverified until it runs: see the owner's list. |
| `bench/update_check.py` (run `upd4`) | 7/8, then the reworked refused-files check alone: pass. **Install** of a test image (0.5.0-ota, 1.73 MB) over USB in 3.5 min. **Boot:** into the other slot, marked VALID by the health check within seconds. **Aborted install** halfway, then a restart: still the test image. **Refused files:** a wrong SHA-256 and a cut-off image refused at END (-224); random bytes refused at the first block or at END; the running slot untouched. **Forced rollback** (`DIAG:OTA:FAILNEXT`): booted PENDING, failed its check, and the CYD went back to the test image by itself. **Back to normal:** installed and VALID. |
| On the CYD after the final flash | Heap 98 KB free, largest block 53 KB (HTTPS needs 40 KB). Phase 5a had 115 KB free; 5 KB of the difference is static RAM, the rest is worth a look later. `SYST:UPD:INST AVR` with no check answers -221; an AVR USB update begins and aborts cleanly. |

## Owner's check list

1. **The AVR build.** If `make -C avr-firmware all image boot boot-size` still hangs, restart the Mac (three
   stuck `avr-gcc`/`avr-size` processes from tonight are in uninterruptible state and can't be killed). It must
   print `bootloader: N bytes of 2048` with N ≤ 2048, and `main.bin` ≤ 14272 bytes.
2. **Decide the GitHub repository**, then set `-DCYD_REPO=\"owner/name\"` in `cyd-firmware/platformio.ini`.
   Until then, Check now says no source is set. Creating the repository and the first tag are yours to do.
3. **Install the AVR bootloader** with the USBasp ([install.md](install.md)): approval needed, as for any write
   to the ATmega16. Afterwards the LCD shows `CYD-DDS v0.2`.
4. **Then an AVR update over USB:** `.venv/bin/python bench/avr_update.py`. It should end with `0,"No error"`
   and `DIAG:PING?` showing `1,0,2`. Pull the CYD's USB halfway through once: after it restarts, the CYD shows
   AVR 0.0, and running the script again finishes the job.
5. **On a network with internet:** Check now, with no repository set, says so. With a developer manifest
   (developer guide, "Updates and releases"), Check now offers the update, and Install installs it and restarts.
6. **A real release:** tag `v0.5.0`, then Check now on a CYD running `0.5.0-dev` offers 0.5.0.
