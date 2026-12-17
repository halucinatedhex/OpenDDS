import pytest

from dds import DDS, LinkError
from ddsmath import freq_to_inc


class FakeSerial:
    def __init__(self, replies):
        self.replies = list(replies)
        self.written = []

    def write(self, data):
        self.written.append(data)

    def readline(self):
        return (self.replies.pop(0) + "\r\n").encode() if self.replies else b""


def make(replies):
    fake = FakeSerial(replies)
    return DDS("fake", serial_factory=lambda port: fake), fake


def test_set_freq_writes_set_inc_little_endian():
    dds, fake = make(["OK 00 -"])
    dds.set_freq(1000)
    inc = freq_to_inc(1000)
    assert fake.written == [("LINK 02" + inc.to_bytes(4, "little").hex().upper() + "\n").encode()]


def test_set_freq_sync_uses_15_cycle_increment():
    dds, fake = make(["OK 00 -"])
    dds.set_freq(1000, sync=True)
    assert fake.written[0] == ("LINK 02" + freq_to_inc(1000, 15).to_bytes(4, "little").hex().upper() + "\n").encode()


def test_err_raises_link_error():
    dds, _ = make(["ERR NO_ACK"])
    with pytest.raises(LinkError, match="NO_ACK"):
        dds.set_freq(1000)


def test_no_answer_raises_link_error():
    dds, _ = make([])
    with pytest.raises(LinkError):
        dds.ping()


def test_link_returns_status_and_payload():
    dds, _ = make(["OK 04 -", "OK 00 010001"])
    assert dds.link(0x03, b"\x07") == (4, b"")
    assert dds.link(0x01) == (0, b"\x01\x00\x01")


def test_bad_status_raises_from_helpers():
    dds, _ = make(["OK 04 -"])
    with pytest.raises(LinkError, match="status 4"):
        dds.wave(7)


def test_status_decodes_payload():
    dds, _ = make(["OK 00 0101785634120300FF"])
    assert dds.status() == {"running": True, "mode": 1, "inc": 0x12345678, "link_errors": 3, "wave_id": 0xFF}


def test_lcd_pads_to_16():
    dds, fake = make(["OK 00 -"])
    dds.lcd(1, "hi")
    assert fake.written[0] == ("LINK 0901" + b"hi".ljust(16).hex().upper() + "\n").encode()


def test_pot_and_pothome():
    dds, fake = make(["OK", "OK"])
    dds.pot("A", 40)
    dds.pothome()
    assert fake.written == [b"POT A 40\n", b"POTHOME\n"]


def test_abort_test_and_info():
    dds, fake = make(["OK", "OK CYD-DDS 0.1 42"])
    dds.abort_test()
    assert dds.info() == 42
    assert fake.written == [b"LINKABORT\n", b"INFO\n"]
