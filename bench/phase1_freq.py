"""Phase 1 frequency accuracy: 40 log-spaced points 1 Hz .. 250 kHz, sine on CH1 (DAC node) and HS on CH2."""

import statistics
import time

import numpy as np

from ddsmath import freq_to_inc, hs_settings, inc_to_freq

# Screen centre for each probe point: the DAC node swings about -0.4..4.4 V, HS 0..5 V
OFFSET = {"sine": -1.9, "hs": -2.5}
POINTS = [float("%.4g" % f) for f in np.logspace(0, np.log10(250000), 40)]


def main():
    from dds import DDS
    from report import open_run, parse_args, ppm, write_report
    from rigol import Rigol, ScopeReadError

    args = parse_args(__doc__)
    run_dir, log = open_run(args.run)
    dds, scope = DDS(args.port), Rigol(args.scope)
    dds.wave(0)
    for source, ch in (("sine", 1), ("hs", 2)):
        if source == "sine":
            dds.set_hs(0)
            dds.run()
        else:
            dds.stop()
        for f in POINTS:
            key = "%s-%g" % (source, f)
            if log.done(key):
                continue
            if source == "sine":
                dds.set_freq(f)
                expected = inc_to_freq(freq_to_inc(f))
            else:
                expected = hs_settings(f)[2]
                dds.set_hs(f)
            vdiv, tdiv = scope.fit(ch, 5.0, expected, offset=OFFSET[source], avg=1)
            time.sleep(max(1.5, 3 * 12 * tdiv))
            try:
                measured = scope.measure("FREQ", ch)
            except ScopeReadError as e:
                log.skip(key, str(e))
                print(key, "skipped:", e)
                continue
            log.record(key, {"source": source, "requested_hz": f, "expected_hz": round(expected, 6),
                             "measured_hz": measured, "error_ppm": ppm(measured, expected)})
            print(key, measured, ppm(measured, expected), "ppm")
    dds.stop()
    dds.set_hs(0)
    pts = log.points()
    summary = []
    for source in ("sine", "hs"):
        e = [p["error_ppm"] for p in pts if p["source"] == source]
        if e:
            summary.append("%s: %d points, median %+.0f ppm, worst %+.0f ppm"
                           % (source, len(e), statistics.median(e), max(e, key=abs)))
    summary.append("median = crystal offset plus the scope's timebase error; the scope's counter resolution "
                   "limits single points")
    write_report(run_dir, "Phase 1 frequency accuracy",
                 ["key", "source", "requested_hz", "expected_hz", "measured_hz", "error_ppm"], pts, summary)


if __name__ == "__main__":
    main()
