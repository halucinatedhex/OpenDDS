"""Phase 1 waveform shape: each built-in wave at 100 Hz and 10 kHz on CH1 (DAC node), compared with its table."""

import os
import re
import time

import numpy as np

WAVE_NAMES = ["sine", "square", "triangle", "sawtooth", "rev sawtooth", "ECG", "noise"]
SOURCE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "avr-firmware", "src", "wavetables.c")


def load_tables() -> list:
    """The 7 tables, read from the AVR source so there is one copy."""
    with open(SOURCE) as f:
        src = f.read()
    bodies = re.findall(r"\[256\] PROGMEM = \{(.*?)\};", src, re.S)
    return [[int(v, 16) for v in re.findall(r"0x[0-9a-fA-F]{2}", b)] for b in bodies]


def shape_error(volts, dt: float, freq: float, table) -> float:
    """RMS difference between a capture and the table, as a fraction of the fitted full-scale swing.

    Each sample's table index is its phase in the period; the unknown start phase (searched in quarter
    steps) and the unknown gain and offset (least squares, gain may be negative) are fitted away."""
    v = np.asarray(volts, float)
    t = np.asarray(table, float)
    pos = np.arange(len(v)) * dt * freq * 256
    span = t.max() - t.min()
    best = np.inf
    for shift in np.arange(0, 256, 0.25):
        x = t[((pos + shift) % 256).astype(int)]
        a, b = np.polyfit(x, v, 1)
        if a == 0:
            continue
        rms = np.sqrt(np.mean((v - (a * x + b)) ** 2)) / (abs(a) * span)
        best = min(best, rms)
    return float(best)


def main():
    from dds import DDS
    from report import open_run, parse_args, write_report
    from rigol import Rigol

    args = parse_args(__doc__)
    run_dir, log = open_run(args.run)
    dds, scope = DDS(args.port), Rigol(args.scope)
    tables = load_tables()
    dds.set_hs(0)
    scope.setup(2, 2.0, 0.001, offset=-2.5, avg=1)   # CH2: sync pulse, 0-5 V
    for w in range(6):
        for f in (100, 10000):
            key = "%s-%d" % (WAVE_NAMES[w], f)
            if log.done(key):
                continue
            # sync mode: a pulse on the HS output (CH2) once per table period gives every wave a stable trigger
            dds.wave(w)
            dds.set_freq(f, sync=True)
            dds.run(sync=True)
            vdiv, tdiv = scope.fit(1, 5.0, f, offset=-1.9, avg=16, trig_ch=2)   # DAC node: about -0.4..4.4 V
            # the DS1052E manages only a few averaged sweeps per second: allow 0.25 s per sweep plus the sweep time
            time.sleep(max(6.0, 16 * (12 * tdiv + 0.25)))
            v = scope.capture(1)
            err = shape_error(v, 12 * tdiv / 600, f, tables[w])
            log.record(key, {"wave": WAVE_NAMES[w], "hz": f, "rms_pct": round(err * 100, 2),
                             "vpp": round(float(v.max() - v.min()), 3)})
            np.save(os.path.join(run_dir, key.replace(" ", "_") + ".npy"), v)
            print(key, "%.2f %%" % (err * 100))
    dds.stop()
    pts = log.points()
    sine100 = [p["rms_pct"] for p in pts if p["key"] == "sine-100"]
    verdict = "PASS" if sine100 and sine100[0] < 2 else "FAIL"
    write_report(run_dir, "Phase 1 waveform shape", ["key", "wave", "hz", "rms_pct", "vpp"], pts,
                 ["sine at 100 Hz: %s %% RMS (target < 2 %%) -> %s" % (sine100[0] if sine100 else "?", verdict),
                  "rms_pct: RMS difference from the table, % of full-scale swing; captures saved as .npy"])


if __name__ == "__main__":
    main()
