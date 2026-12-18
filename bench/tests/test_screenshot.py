import struct
import zlib

from screenshot import rgb565_to_rgb888, write_png


def test_rgb565_conversion():
    assert rgb565_to_rgb888(bytes([0xF8, 0x00])) == bytes([255, 0, 0])
    assert rgb565_to_rgb888(bytes([0x07, 0xE0])) == bytes([0, 255, 0])
    assert rgb565_to_rgb888(bytes([0x00, 0x1F])) == bytes([0, 0, 255])
    assert rgb565_to_rgb888(bytes([0xFF, 0xFF])) == bytes([255, 255, 255])


def test_png_roundtrip(tmp_path):
    p = tmp_path / "x.png"
    write_png(str(p), 2, 1, bytes([1, 2, 3, 4, 5, 6]))
    data = p.read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    w, h = struct.unpack(">II", data[16:24])
    assert (w, h) == (2, 1)
    idat = data.index(b"IDAT")
    n = struct.unpack(">I", data[idat - 4:idat])[0]
    assert zlib.decompress(data[idat + 4:idat + 4 + n]) == bytes([0, 1, 2, 3, 4, 5, 6])
