"""Phase 1 link soak: 10 000 cycles of PING, SET_INC, RUN, STATUS, with an abort test every 500 cycles."""

import random
import time

from ddsmath import freq_to_inc

CYCLES = 10000
ABORT_EVERY = 500
MAX_INC = freq_to_inc(250000)


def soak_cycle(dds, inc: int):
    """One cycle. Returns None, or a description of what went wrong. LinkError propagates."""
    dds.ping()
    status, _ = dds.link(0x02, inc.to_bytes(4, "little"))
    if status != 0:
        return "SET_INC status %d" % status
    dds.run()
    st = dds.status()
    if not st["running"]:
        return "not running after RUN"
    if st["inc"] != inc:
        return "inc read back 0x%08X, sent 0x%08X" % (st["inc"], inc)
    return None


def abort_check(dds):
    before = dds.status()
    dds.abort_test()
    dds.ping()
    after = dds.status()
    if after["running"] != before["running"]:
        return "running changed across the abort"
    if after["link_errors"] != (before["link_errors"] + 1) % 65536:
        return "AVR link_errors %d -> %d, expected +1" % (before["link_errors"], after["link_errors"])
    return None


def main():
    from dds import DDS, LinkError
    from report import open_run, parse_args, write_report

    args = parse_args(__doc__, lambda p: p.add_argument("--cycles", type=int, default=CYCLES))
    run_dir, log = open_run(args.run)
    dds = DDS(args.port)
    dds.wave(0)
    last_errors = dds.info()
    t0 = time.time()
    for i in range(args.cycles):
        key = "c%05d" % i
        if log.done(key):
            continue
        inc = random.Random(i).randint(1, MAX_INC)
        err, transactions = None, 4
        try:
            err = soak_cycle(dds, inc)
            if err is None and i % ABORT_EVERY == ABORT_EVERY - 1:
                transactions += 3
                err = abort_check(dds)
                err = err and "abort test: " + err
        except LinkError as e:
            err = str(e)
        errors = dds.info()
        log.record(key, {"cycle": i, "ok": err is None, "error": err or "", "transactions": transactions,
                         "retries": errors - last_errors})
        last_errors = errors
        if err:
            print(key, err)
        if i % 500 == 0:
            print("%s  %.0f s" % (key, time.time() - t0))
    dds.stop()
    pts = log.points()
    fails = [p for p in pts if not p["ok"]]
    retries = sum(p["retries"] for p in pts)
    tx = sum(p["transactions"] for p in pts)
    rate = retries / tx if tx else 0
    verdict = "PASS" if not fails and rate < 0.001 else "FAIL"
    write_report(run_dir, "Phase 1 link soak", ["key", "ok", "error", "transactions", "retries"],
                 fails or pts[-5:],
                 ["%d cycles, %d failures after retries, %d retried attempts in %d transactions (%.4f %%) -> %s"
                  % (len(pts), len(fails), retries, tx, rate * 100, verdict),
                  "pass: 0 failures and retry rate < 0.1 %; table lists the failures (or the last 5 cycles)"])


if __name__ == "__main__":
    main()
