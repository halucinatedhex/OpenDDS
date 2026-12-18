import pytest

from dds import DDS, LinkError
from ddsmath import freq_to_inc

OK = '1;0,"No error"'


class FakeSerial:
    def __init__(self, replies):
        self.replies = list(replies)
        self.written = []

    def write(self, data):
        self.written.append(data)

    def readline(self):
        return (self.replies.pop(0) + "\r\n").encode() if self.replies else b""


def make(replies):
    fake = FakeSerial([OK] + replies)          # the *CLS on open
    dds = DDS("fake", serial_factory=lambda port: fake)
    fake.written.clear()
    return dds, fake


def sent(fake):
    return b"".join(fake.written).decode()


def test_every_command_is_followed_by_an_error_check():
    dds, fake = make(["1000", OK])
    assert dds.scpi("FREQ?") == "1000"
    assert sent(fake) == "FREQ?\n*OPC?;:SYST:ERR?\n"


def test_command_without_reply_returns_empty():
    dds, fake = make([OK])
    assert dds.scpi("FREQ 10") == ""


def test_scpi_error_raises_with_the_error_text():
    dds, _ = make(['1;-222,"Data out of range"'])
    with pytest.raises(LinkError, match="-222"):
        dds.scpi("FREQ 1e9")


def test_no_answer_raises_link_error():
    dds, _ = make([])
    with pytest.raises(LinkError):
        dds.scpi("FREQ?")


def test_set_freq_writes_set_inc_little_endian():
    dds, fake = make(["00,-", OK])
    dds.set_freq(1000)
    inc = freq_to_inc(1000)
    assert sent(fake).startswith('DIAG:LINK? "02' + inc.to_bytes(4, "little").hex().upper() + '"\n')


def test_set_freq_sync_uses_15_cycle_increment():
    dds, fake = make(["00,-", OK])
    dds.set_freq(1000, sync=True)
    assert sent(fake).startswith('DIAG:LINK? "02' + freq_to_inc(1000, 15).to_bytes(4, "little").hex().upper() + '"\n')


def test_link_returns_status_and_payload():
    dds, _ = make(["04,-", OK, "00,010001", OK])
    assert dds.link(0x03, b"\x07") == (4, b"")
    assert dds.link(0x01) == (0, b"\x01\x00\x01")


def test_link_failure_raises():
    dds, _ = make(['1;-240,"Hardware error"'])
    with pytest.raises(LinkError, match="-240"):
        dds.ping()


def test_bad_status_raises_from_helpers():
    dds, _ = make(["04,-", OK])
    with pytest.raises(LinkError, match="status 4"):
        dds.wave(7)


def test_status_decodes_payload():
    dds, _ = make(["00,0101785634120300FF", OK])
    assert dds.status() == {"running": True, "mode": 1, "inc": 0x12345678, "link_errors": 3, "wave_id": 0xFF}


def test_lcd_pads_to_16():
    dds, fake = make(["00,-", OK])
    dds.lcd(1, "hi")
    assert sent(fake).startswith('DIAG:LINK? "0901' + b"hi".ljust(16).hex().upper() + '"\n')


def test_pot_and_pothome():
    dds, fake = make([OK, OK])
    dds.pot("A", 40)
    dds.pothome()
    assert sent(fake) == "DIAG:POT A,40\n*OPC?;:SYST:ERR?\nDIAG:POTHOME\n*OPC?;:SYST:ERR?\n"


def test_abort_test_and_info():
    dds, fake = make([OK, "42", OK])
    dds.abort_test()
    assert dds.info() == 42
    assert sent(fake).startswith("DIAG:LINKABORT\n")


def test_ping_returns_versions():
    dds, _ = make(["1,0,1", OK])
    assert dds.ping() == "1,0,1"
