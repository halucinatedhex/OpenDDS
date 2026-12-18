"""Phase 3 SCPI regression over USB: round trips, error codes, presets, output and sweep on the scope, and 1000
random valid commands. Scope CH1 on the DAC node (as in phase 1)."""

import math
import random
import time

ROUND_TRIPS = [
    ("FREQ 1234.5", "FREQ?", "1234.5"),
    ("FREQ 2.5kHz", "FREQ?", "2500"),
    ("FREQ MAX", "FREQ?", "250000"),
    ("FREQ MIN", "FREQ?", "0.01"),
    ("SOUR:FREQ 1000", "SOURCE:FREQUENCY?", "1000"),
    ("FUNC SQU", "FUNC?", "SQU"),
    ("FUNC NRAMP", "FUNC?", "NRAM"),
    ("FUNC SIN", "FUNC?", "SIN"),
    ("VOLT:OFFS 0;VOLT 4", "VOLT?", "4"),
    ("VOLT:OFFS 0.5", "VOLT:OFFS?", "0.5"),
    ("VOLT:OFFS 0;VOLT 1", "VOLT?;VOLT:OFFS?", "1;0"),
    ("OUTP:SYNC ON", "OUTP:SYNC?;HS:STAT?", "1;0"),
    ("HS:FREQ 5000;HS:STAT ON", "HS:STAT?;OUTP:SYNC?;HS:FREQ?", "1;0;5000"),
    ("HS:STAT OFF", "HS:STAT?", "0"),
    ("SWE:STAR 100;SWE:STOP 1000;SWE:TIME 2;SWE:SPAC LOG", "SWE:STAR?;SWE:STOP?;SWE:TIME?;SWE:SPAC?", "100;1000;2;LOG"),
    ("SWE:SPAC LIN", "SWE:SPAC?", "LIN"),
    ("OUTP ON", "OUTP?", "1"),
    ("OUTP OFF", "OUTP?", "0"),
    ("", "CAL:STAT?", "NOMINAL"),
    ("", "*OPC?", "1"),
]

ERRORS = [
    ("FREQ 300kHz", -222), ("FREQ", -109), ("FREQ 1,2", -108), ("FREQ \"x\"", -104), ("FREQ 1QQ", -131),
    ("BOGUS", -113), ("FUNC FOO", -224), ("VOLT 11", -222), ("VOLT:OFFS 0;VOLT 9;VOLT:OFFS 1", -222),
    ("*RCL 10", -224), ("DATA:USER 1,2,3", -109), ("DIAG:LINK? \"0G\"", -104), ("*IDN", -113),
]


def random_command(rng):
    """One valid command and the queries that must read it back."""
    kind = rng.choice(["freq", "func", "levels", "outp"])
    if kind == "freq":
        f = float("%.6g" % (10 ** rng.uniform(-2, math.log10(250000))))
        return "FREQ %s" % ("%.6g" % f), "FREQ?", lambda r: abs(float(r) - f) <= 1e-9 * f
    if kind == "func":
        w = rng.choice(["SIN", "SQU", "TRI", "RAMP", "NRAM", "ECG", "NOIS"])
        return "FUNC " + w, "FUNC?", lambda r: r == w
    if kind == "levels":
        v = round(rng.uniform(0.2, 9.0), 3)
        g = v / 5
        room = 5 - v / 2 - 0.01
        o = round(max(-room, min(room, rng.uniform(-1.8 * g, 1.8 * g))), 3)
        return ("VOLT:OFFS 0;VOLT %g;VOLT:OFFS %g" % (v, o), "VOLT?;VOLT:OFFS?",
                lambda r: [float(x) for x in r.split(";")] == [v, o])
    on = rng.choice([0, 1])
    return "OUTP %d" % on, "OUTP?", lambda r: r == str(on)


def main():
    from dds import DDS, LinkError
    from report import open_run, parse_args, write_report
    from rigol import Rigol, ScopeReadError

    args = parse_args(__doc__)
    run_dir, log = open_run(args.run)
    dds = DDS(args.port)
    dds.scpi("*RST")

    def check(key, fn):
        if log.done(key):
            return
        try:
            ok, detail = fn()
        except (LinkError, ScopeReadError) as e:
            ok, detail = False, str(e)
        log.record(key, {"pass": ok, "detail": detail})
        print(key, "PASS" if ok else "FAIL", detail)

    idn = dds.scpi("*IDN?")
    check("idn", lambda: (idn.startswith("CYD-DDS,DDS-1,") and idn.endswith("/0.1"), idn))

    for i, (cmd, q, want) in enumerate(ROUND_TRIPS):
        def rt(cmd=cmd, q=q, want=want):
            if cmd:
                dds.scpi(cmd)
            got = dds.scpi(q)
            return got == want, "%s -> %s" % (q, got)
        check("rt-%02d" % i, rt)

    for i, (line, code) in enumerate(ERRORS):
        def err(line=line, code=code):
            dds.scpi("*RST")
            try:
                dds.scpi(line)
                return False, "no error"
            except LinkError as e:
                return (" -> %d," % code) in str(e), str(e)
        check("err-%02d" % i, err)

    def presets():
        dds.scpi("*RST;FREQ 4321;FUNC TRI;VOLT 2;VOLT:OFFS 0.25;*SAV 9;*RST")
        dds.scpi("*RCL 9")
        got = dds.scpi("FREQ?;FUNC?;VOLT?;VOLT:OFFS?")
        return got == "4321;TRI;2;0.25", got
    check("presets", presets)

    scope = Rigol(args.scope)

    def output_on_scope():
        dds.scpi("*RST;FUNC SIN;FREQ 1000;OUTP ON")
        scope.fit(1, 5.0, 1000, offset=-1.9, avg=1)
        time.sleep(1.5)
        f = scope.measure("FREQ", 1)
        return abs(f - 1000) < 10, "%.1f Hz" % f
    check("scope-1k", output_on_scope)

    def output_off_on_scope():
        dds.scpi("OUTP OFF")
        time.sleep(1.0)
        vpp = scope.measure("VPP", 1, abs_tol=0.05)
        return vpp < 0.3, "%.3f Vpp with output off" % vpp
    check("scope-off", output_off_on_scope)

    def sweep_on_scope():
        dds.scpi("*RST;FUNC SIN;SWE:STAR 200;SWE:STOP 2000;SWE:TIME 30;SWE:SPAC LIN;OUTP ON;SWE:STAT ON")
        scope.fit(1, 5.0, 200, offset=-1.9, avg=1)
        reads = []
        for _ in range(4):
            time.sleep(4)
            reads.append(scope.measure("FREQ", 1))
        dds.scpi("SWE:STAT OFF")
        rising = all(b > a for a, b in zip(reads, reads[1:]))
        inside = all(150 < f < 2200 for f in reads)
        return rising and inside, "readings %s Hz" % ", ".join("%.0f" % f for f in reads)
    check("scope-sweep", sweep_on_scope)

    def fuzz():
        rng = random.Random(3)
        bad = []
        for i in range(1000):
            cmd, q, ok = random_command(rng)
            dds.scpi(cmd)
            got = dds.scpi(q)
            if not ok(got):
                bad.append("%s / %s -> %s" % (cmd, q, got))
        return not bad, "%d mismatches %s" % (len(bad), bad[:3])
    check("fuzz-1000", fuzz)

    dds.scpi("*RST")
    pts = log.points()
    passed = sum(1 for p in pts if p.get("pass"))
    write_report(run_dir, "Phase 3 SCPI regression", ["key", "pass", "detail"], pts,
                 ["%d/%d checks passed" % (passed, len(pts)), "transport: USB serial; firmware " + idn])


if __name__ == "__main__":
    main()
