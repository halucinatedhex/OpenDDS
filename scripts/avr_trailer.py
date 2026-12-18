#!/usr/bin/env python3
"""Append the bootloader's trailer to an AVR application image (avr-firmware/src/boot/bootproto.h).

The bootloader starts the application only if the trailer at 0x37FC (length u16 LE, CRC-16/CCITT-FALSE u16 LE)
matches. Updates from the CYD write the trailer themselves; this is for the one-time USBasp install
(make -C avr-firmware boot-flash).

    avr_trailer.py build/main.bin build/app-with-trailer.bin
    avr_trailer.py --merge build/app-with-trailer.bin build/boot.bin build/full.bin   (the whole 16 KB flash)
"""
import sys

APP_SIZE = 14336
APP_MAX = APP_SIZE - 64
TRAILER = APP_SIZE - 4


def crc16(data: bytes) -> int:
    c = 0xFFFF
    for b in data:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


def with_trailer(app: bytes) -> bytes:
    if not 0 < len(app) <= APP_MAX:
        raise ValueError("the application is %d bytes; it must be 1..%d" % (len(app), APP_MAX))
    out = bytearray(b"\xff" * APP_SIZE)
    out[:len(app)] = app
    out[TRAILER:] = len(app).to_bytes(2, "little") + crc16(app).to_bytes(2, "little")
    return bytes(out)


FLASH = 16384
BOOT_MAX = FLASH - APP_SIZE


def merge(app_with_trailer: bytes, boot: bytes) -> bytes:
    if len(app_with_trailer) != APP_SIZE:
        raise ValueError("the application area must be %d bytes" % APP_SIZE)
    if not 0 < len(boot) <= BOOT_MAX:
        raise ValueError("the bootloader is %d bytes; it must be 1..%d" % (len(boot), BOOT_MAX))
    return app_with_trailer + boot + b"\xff" * (BOOT_MAX - len(boot))


def main(argv=None) -> int:
    argv = sys.argv[1:] if argv is None else argv
    if len(argv) == 4 and argv[0] == "--merge":
        try:
            out = merge(open(argv[1], "rb").read(), open(argv[2], "rb").read())
        except ValueError as e:
            print("avr_trailer: %s" % e, file=sys.stderr)
            return 1
        with open(argv[3], "wb") as f:
            f.write(out)
        print("%s: %d bytes" % (argv[3], len(out)))
        return 0
    if len(argv) != 2:
        print(__doc__.strip().splitlines()[-1].strip(), file=sys.stderr)
        return 2
    with open(argv[0], "rb") as f:
        app = f.read()
    try:
        out = with_trailer(app)
    except ValueError as e:
        print("avr_trailer: %s" % e, file=sys.stderr)
        return 1
    with open(argv[1], "wb") as f:
        f.write(out)
    print("%s: %d-byte application, CRC %04X" % (argv[1], len(app), crc16(app)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
