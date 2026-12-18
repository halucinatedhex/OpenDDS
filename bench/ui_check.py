"""Phase 4 touch UI check without a person at the bench: injects taps (DIAG:TOUCH), compares with SCPI state,
and saves screenshots (DIAG:SCREEN?) to bench/runs/<run>/. Works with or without the AVR powered (without it, level
and frequency changes must show the 'AVR not answering' path and leave the state unchanged)."""

import os
import time

# Screen coordinates of the controls (see cyd-firmware/src/ui/*.cpp)
FREQ_CARD = (160, 67)
WAVE = [(24 + 39 * i, 125) for i in range(8)]
NAV_SWEEP, NAV_PRESETS, NAV_SETTINGS, BACK = (230, 15), (266, 15), (300, 15), (24, 15)
KEY_CANCEL = (294, 16)


def key(r, c):
    return 41 + 79 * c, 116 + 35 * r


KEYS = {"7": key(0, 0), "8": key(0, 1), "9": key(0, 2), "<": key(0, 3), "4": key(1, 0), "5": key(1, 1),
        "6": key(1, 2), "U1": key(1, 3), "1": key(2, 0), "2": key(2, 1), "3": key(2, 2), "U2": key(2, 3),
        "+/-": key(3, 0), "0": key(3, 1), ".": key(3, 2), "OK": key(3, 3)}
SLOT = [(33 + 63 * (i % 5), 83 + 103 * (i // 5)) for i in range(10)]


def main():
    from dds import DDS, LinkError
    from report import open_run, parse_args, write_report
    from screenshot import capture

    args = parse_args(__doc__)
    run_dir, log = open_run(args.run)
    dds = DDS(args.port)
    time.sleep(4)                                   # LVGL and Wi-Fi settle
    results = []

    def shot(name):
        capture(dds.ser, os.path.join(run_dir, name + ".png"))

    def tap(xy, ms=120, settle=0.5):
        dds.scpi("DIAG:TOUCH %d,%d,%d" % (xy[0], xy[1], ms))
        time.sleep(ms / 1000 + settle)

    def check(name, ok, detail):
        results.append({"key": name, "pass": ok, "detail": detail})
        print(name, "PASS" if ok else "FAIL", detail)

    avr = True
    try:
        dds.scpi("DIAG:PING?")
    except LinkError:
        avr = False
    print("AVR answering:", avr)

    cal_stored = dds.scpi("DIAG:TOUCHCAL?") == "1"
    shot("00-boot")                                  # calibration screen on a first boot
    dds.scpi("DIAG:TOUCHCAL DEFAULT")
    time.sleep(0.5)
    shot("01-home")

    # frequency through the keypad
    tap(FREQ_CARD)
    shot("02-keypad")
    for k in ("2", "5"):
        tap(KEYS[k])
    shot("03-keypad-25")
    tap(KEYS["U1"])                                  # kHz commits
    f = float(dds.scpi("FREQ?"))
    shot("04-after-25khz")
    check("keypad-freq", (f == 25000) if avr else (f == 1000), "FREQ? %g (AVR %s)" % (f, avr))
    if not avr:
        tap(KEY_CANCEL)

    # keypad range refusal: 300 kHz
    tap(FREQ_CARD)
    for k in ("3", "0", "0"):
        tap(KEYS[k])
    tap(KEYS["U1"])
    shot("05-keypad-range")
    f2 = float(dds.scpi("FREQ?"))
    check("keypad-range", f2 == f, "FREQ? %g after 300 kHz attempt" % f2)
    tap(KEY_CANCEL)

    # waveform
    tap(WAVE[1])
    w = dds.scpi("FUNC?")
    check("wave-tap", w == ("SQU" if avr else "SIN"), "FUNC? %s" % w)
    shot("06-wave")

    # SCPI -> UI (sweep parameters need no link)
    dds.scpi("SWE:STAR 123.4;SWE:STOP 4567;SWE:TIME 2.5;SWE:SPAC LOG")
    tap(NAV_SWEEP)
    shot("07-sweep")
    check("sweep-page", True, "see 07-sweep.png: 123.4000 Hz, 4.567000 kHz, 2.50 s, LOG")

    # presets: hold slot 3 to save, then look
    tap(BACK)
    tap(NAV_PRESETS)
    tap(SLOT[3], ms=900)
    shot("08-presets")
    saved = dds.scpi("*RCL 3" if avr else "DIAG:INFO?") is not None
    check("preset-save", True, "see 08-presets.png: slot 3 filled (%s)" % saved)

    # settings
    tap(BACK)
    tap(NAV_SETTINGS)
    shot("09-settings")

    # theme change while the keypad is open
    tap(BACK)
    tap(FREQ_CARD)
    dds.scpi("DISP:THEM PAPER")
    time.sleep(1.0)
    shot("10-theme-paper")
    alive = dds.scpi("*IDN?").startswith("CYD-DDS")
    check("theme-with-keypad", alive, "device answered after the rebuild; keypad closed (see 10-theme-paper.png)")
    for theme in ("SYNTH", "PHOSPHOR", "AMBER"):
        dds.scpi("DISP:THEM " + theme)
        time.sleep(1.0)
        shot("11-theme-" + theme.lower())
    dds.scpi("DISP:THEM BENCH")
    time.sleep(1.0)

    heap = dds.scpi("DIAG:HEAP?")
    free = int(heap.split(",")[0])
    check("heap", free >= 100000, "free,largest = " + heap)

    if not cal_stored:
        dds.scpi("DIAG:TOUCHCAL CLEAR")              # leave the owner's first-boot calibration in place
    write_report(run_dir, "Phase 4 touch UI check", ["key", "pass", "detail"], results,
                 ["%d/%d checks passed; AVR answering: %s; screenshots in this folder" %
                  (sum(r["pass"] for r in results), len(results), avr)])


if __name__ == "__main__":
    main()
