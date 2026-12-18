"""Phase 5b bench check: the CYD's update path over USB (no network needed).

Installs the [env:cyd_otatest] image (same firmware, version 0.5.0-ota) through SYST:UPD:LOC:*, watches it boot
pending-verify and pass its health check, then checks an aborted install, a wrong SHA-256, an invalid image, and
a forced rollback (DIAG:OTA:FAILNEXT), and ends back on the normal image.

    pio run -e cyd -e cyd_otatest        (in cyd-firmware/), then
    .venv/bin/python bench/update_check.py --run upd1
"""

import hashlib
import json
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from report import open_run, parse_args  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = os.path.join(HERE, "..", "cyd-firmware", ".pio", "build")
BLOCK = 1024
_ERR = re.compile(r'^(-?\d+),"(.*)"$')
_LOG = re.compile(r"^([EWID] \(\d+\)|updater:)")   # ESP-IDF log lines and the updater's own notes


def is_log(line: str) -> bool:
    return bool(_LOG.match(line))


def block_line(data: bytes) -> bytes:
    """SYST:UPD:LOC:DATA with a definite-length block."""
    n = str(len(data)).encode()
    return b"SYST:UPD:LOC:DATA #" + str(len(n)).encode() + n + data + b"\n"


def chunks(data: bytes, size: int = BLOCK):
    for i in range(0, len(data), size):
        yield data[i:i + size]


def parse_ota(reply: str) -> dict:
    """'ota_1,PENDING,57' -> {'slot': 'ota_1', 'state': 'PENDING', 'left': 57}"""
    slot, state, left = reply.split(",")
    return {"slot": slot, "state": state, "left": int(left)}


class Port:
    def __init__(self, port):
        import serial
        self.name = port
        self.ser = serial.Serial(port, 115200, timeout=3)
        self.settle()

    def settle(self, wait=8.0):
        time.sleep(wait)
        self.ser.reset_input_buffer()

    def line(self, timeout=3.0) -> str:
        """The next line that isn't a log line ('' on timeout)."""
        self.ser.timeout = timeout
        while True:
            got = self.ser.readline().decode(errors="replace").strip()
            if not is_log(got):
                return got

    def q(self, cmd: str, timeout=3.0) -> str:
        self.ser.write((cmd + "\n").encode())
        return self.line(timeout)

    def err(self, timeout=3.0) -> str:
        return self.q("SYST:ERR?", timeout)

    def do(self, cmd: str, timeout=3.0) -> str:
        """A command, then its error (the line runs before SYST:ERR? is read)."""
        self.ser.write((cmd + "\n").encode())
        return self.err(timeout)

    def clear(self):
        while True:
            e = self.err()
            if not e or e.startswith("0,"):
                return


def begin_line(size: int, sha: str, part: str = "CYD") -> str:
    return 'SYST:UPD:LOC:BEG %d,"%s"' % (size, sha) + ("" if part == "CYD" else "," + part)


def send_image(p: Port, data: bytes, sha: str = None, stop_at: int = None, log=print, part: str = "CYD") -> str:
    """BEGIN, the blocks (each confirmed with *OPC?, so the CYD's RX buffer can't overrun), END. Returns END's error."""
    sha = sha or hashlib.sha256(data).hexdigest()
    p.clear()   # e.g. -240 from start-up, when the AVR isn't powered
    e = p.do(begin_line(len(data), sha, part), timeout=90)   # erases the slot first
    if not e.startswith("0,"):
        return "BEGIN: " + e
    t0 = time.time()
    for i, c in enumerate(chunks(data)):
        if stop_at is not None and i * BLOCK >= stop_at:
            return "stopped"
        p.ser.write(block_line(c))
        p.ser.write(b"*OPC?\n")
        got = p.line(10)
        if got != "1":
            return "block %d: %r %s" % (i, got, p.err())
        if i == 0:
            e = p.err()   # the first block is where the CYD checks the image's header
            if not e.startswith("0,"):
                return "DATA: " + e
        if i % 256 == 0:
            log("  %d / %d KB (%.0f s)" % (i, len(data) // BLOCK, time.time() - t0))
    e = p.err()
    if not e.startswith("0,"):
        return "DATA: " + e
    return p.do("SYST:UPD:LOC:END", timeout=30)


def wait_state(p: Port, want: str, limit=90.0) -> dict:
    t0 = time.time()
    st = {}
    while time.time() - t0 < limit:
        r = p.q("DIAG:OTA?")
        if r.count(",") == 2:
            st = parse_ota(r)
            if st["state"] == want:
                return st
        time.sleep(2)
    return st


def reboot(p: Port):
    p.ser.write(b"SYST:REB\n")
    p.settle(10)


def check_bad_files(p: Port, image: bytes):
    """(ok, detail) for the refused-files check."""
    head = image[:8 * BLOCK]   # a real image's start passes the header check on the first block
    e1 = send_image(p, head, sha="0" * 64)
    p.do("SYST:UPD:LOC:ABOR")
    e2 = send_image(p, head)                      # right hash, but not a whole image
    p.do("SYST:UPD:LOC:ABOR")
    e3 = send_image(p, os.urandom(8 * BLOCK))     # not an image at all
    s3 = p.q("SYST:UPD:STAT?")
    p.do("SYST:UPD:LOC:ABOR")
    ota = p.q("DIAG:OTA?")
    junk_refused = e3.startswith("DATA: -240") or e3.startswith("-224")   # at the first block or at END
    return (e1.startswith("-224") and e2.startswith("-224") and junk_refused,
            "wrong sha: %s / cut off: %s / junk: %s %s / %s" % (e1, e2, e3, s3, ota))


def main():
    a = parse_args("phase 5b: update over USB, health check and rollback")
    run_dir, _ = open_run(a.run)
    normal = open(os.path.join(BUILD, "cyd", "firmware.bin"), "rb").read()
    test = open(os.path.join(BUILD, "cyd_otatest", "firmware.bin"), "rb").read()
    p = Port(a.port)
    p.clear()
    results = []

    def check(name, ok, detail):
        results.append({"check": name, "ok": bool(ok), "detail": detail})
        print("%-22s %s  %s" % (name, "PASS" if ok else "FAIL", detail), flush=True)

    start = parse_ota(p.q("DIAG:OTA?"))
    idn0 = p.q("*IDN?")
    check("boot-state", start["state"] in ("VALID", "UNDEFINED"), "%s %s" % (start, idn0))

    # an update check with no network or no source fails in words, and gives TLS's block back each time
    heaps = []
    for _ in range(2):
        p.do("SYST:UPD:CHEC")
        time.sleep(1)
        st = p.q("SYST:UPD:STAT?", 30)
        heaps.append(p.q("DIAG:HEAP?"))
    largest = [int(h.split(",")[1]) for h in heaps]
    check("check-offline", st.startswith('"FAILED"') and abs(largest[0] - largest[1]) <= 1024,
          "%s heap %s" % (st, heaps))

    # 1. install the test image, reboot: pending-verify, then valid, new version
    e = send_image(p, test)
    check("install-test-image", e.startswith("0,"), "%s %s" % (e, p.q("SYST:UPD:STAT?")))
    reboot(p)
    st = parse_ota(p.q("DIAG:OTA?"))
    # the health check passes within a few seconds of boot, so PENDING may already be over by the first query
    moved = st["slot"] != start["slot"] and st["state"] in ("PENDING", "VALID")
    st2 = wait_state(p, "VALID", 70)
    idn = p.q("*IDN?")
    check("boots-pending-then-valid", moved and st2.get("state") == "VALID" and "0.5.0-ota" in idn,
          "after reboot %s, then %s, %s" % (st, st2, idn))
    test_slot = st2.get("slot")

    # 2. an install cut off halfway, then a reset: still the test image
    e = send_image(p, normal, stop_at=len(normal) // 2)
    p.do("SYST:UPD:LOC:ABOR")
    reboot(p)
    st = parse_ota(p.q("DIAG:OTA?"))
    idn = p.q("*IDN?")
    check("aborted-install-harmless", st["slot"] == test_slot and "0.5.0-ota" in idn, "%s %s" % (st, idn))

    # 3. refused files: a wrong SHA-256 and a cut-off image (both at END), and junk (at the first block)
    check("bad-files-refused", *check_bad_files(p, normal))

    # 4. forced health-check failure: boots pending, rolls back to the test image by itself
    p.do("DIAG:OTA:FAILNEXT")
    e = send_image(p, normal)
    p.ser.write(b"SYST:REB\n")
    p.settle(6)
    st = parse_ota(p.q("DIAG:OTA?"))
    p.settle(25)   # FAILNEXT fails the check 15 s after boot; the bootloader then starts the old slot
    st2 = parse_ota(p.q("DIAG:OTA?"))
    idn = p.q("*IDN?")
    check("forced-rollback", e.startswith("0,") and st["state"] == "PENDING" and st2["slot"] == test_slot and "0.5.0-ota" in idn,
          "install %s; after reboot %s; after the failed check %s, %s" % (e, st, st2, idn))

    # 5. back to the normal image
    e = send_image(p, normal)
    reboot(p)
    st = wait_state(p, "VALID", 70)
    idn = p.q("*IDN?")
    check("back-to-normal", e.startswith("0,") and st.get("state") == "VALID" and "0.5.0-ota" not in idn, "install %s; %s %s" % (e, st, idn))

    with open(os.path.join(run_dir, "results.json"), "w") as f:
        json.dump(results, f, indent=1)
    failed = [r for r in results if not r["ok"]]
    print("%d/%d PASS" % (len(results) - len(failed), len(results)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
