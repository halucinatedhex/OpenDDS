"""Save the CYD's screen as a PNG: sends DIAG:SCREEN? over USB and reads back 320x240 RGB565 (big-endian)."""

import argparse
import struct
import time
import zlib

W, H = 320, 240


def rgb565_to_rgb888(data: bytes) -> bytes:
    out = bytearray()
    for i in range(0, len(data) - 1, 2):
        v = data[i] << 8 | data[i + 1]
        r, g, b = (v >> 11) & 0x1F, (v >> 5) & 0x3F, v & 0x1F
        out += bytes(((r * 255 + 15) // 31, (g * 255 + 31) // 63, (b * 255 + 15) // 31))
    return bytes(out)


def write_png(path: str, w: int, h: int, rgb: bytes):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)
    rows = b"".join(b"\x00" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def capture(ser, path: str):
    """ser: an open pyserial port to the CYD (after boot)."""
    ser.reset_input_buffer()
    ser.write(b"DIAG:SCREEN?\n")
    head = ser.read(2)
    if head != b"#6":
        raise IOError("no screen block (got %r)" % (head + ser.read(64)))
    n = int(ser.read(6))
    data = bytearray()
    deadline = time.time() + 60
    while len(data) < n and time.time() < deadline:
        data += ser.read(n - len(data))
    ser.readline()                         # trailing newline
    if len(data) != n:
        raise IOError("short screen block: %d of %d bytes" % (len(data), n))
    write_png(path, W, H, rgb565_to_rgb888(bytes(data)))


def main():
    import serial

    from report import default_port

    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--out", required=True)
    p.add_argument("--port", default=default_port())
    p.add_argument("--no-reset-wait", action="store_true", help="skip the 4 s boot wait")
    a = p.parse_args()
    ser = serial.Serial(a.port, 115200, timeout=5)
    if not a.no_reset_wait:
        time.sleep(4)
    capture(ser, a.out)
    print("wrote", a.out)


if __name__ == "__main__":
    main()
