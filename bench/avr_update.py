#!/usr/bin/env python3
"""Update the ATmega16 application over USB, through the CYD and the AVR bootloader (docs/install.md first).

    .venv/bin/python bench/avr_update.py [avr-firmware/build/main.bin] [--port /dev/cu.usbserial-XXXX]

Sends the image with SYST:UPD:LOC:BEG <size>,"<sha256>",AVR, then reports the CYD's words and the AVR's version.
"""
import argparse
import glob
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import update_check as u  # noqa: E402


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.strip().splitlines()[0])
    ap.add_argument("image", nargs="?", default=os.path.join(os.path.dirname(__file__), "..", "avr-firmware", "build", "main.bin"))
    ap.add_argument("--port", default=None)
    a = ap.parse_args(argv)
    data = open(a.image, "rb").read()
    port = a.port or (sorted(glob.glob("/dev/cu.usbserial-*")) or [None])[0]
    if not port:
        print("no CYD found (/dev/cu.usbserial-*)")
        return 1
    p = u.Port(port)
    print("before:", p.q("DIAG:PING?"))
    e = u.send_image(p, data, part="AVR")
    print("result:", e, p.q("SYST:UPD:STAT?", timeout=5))
    if e.startswith("0,"):
        p.settle(12)   # the CYD restarts 2 s after a successful AVR update
        p.clear()
    print("after:", p.q("DIAG:PING?"), p.q("*IDN?"), "heap:", p.q("DIAG:HEAP?"))
    return 0 if e.startswith("0,") else 1


if __name__ == "__main__":
    sys.exit(main())
