"""avr_trailer.py: the application image the bootloader accepts as valid (for the one USBasp install)."""
import pytest

import avr_trailer as t


def test_crc16_check_value():
    assert t.crc16(b"123456789") == 0x29B1   # CRC-16/CCITT-FALSE, as avr-firmware/src/boot/bootproto.c


def test_trailer_layout():
    app = bytes(range(200))
    out = t.with_trailer(app)
    assert len(out) == 14336
    assert out[:200] == app
    assert out[200:0x37FC] == b"\xff" * (0x37FC - 200)
    assert out[0x37FC:] == bytes([200, 0]) + t.crc16(app).to_bytes(2, "little")


def test_too_big_or_empty_refused():
    with pytest.raises(ValueError):
        t.with_trailer(b"\x00" * 14273)
    with pytest.raises(ValueError):
        t.with_trailer(b"")


def test_cli(tmp_path):
    src, dst = tmp_path / "main.bin", tmp_path / "out.bin"
    src.write_bytes(b"\x0c\x94" * 50)
    assert t.main([str(src), str(dst)]) == 0
    assert dst.read_bytes() == t.with_trailer(src.read_bytes())
