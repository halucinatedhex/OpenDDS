"""Client for the CYD's SCPI interface over USB serial (phase 3 firmware).

The raw helpers (set_freq, wave, run, stop...) send link frames through DIAG:LINK?, exactly as the phase 1 tools
did, so the phase 1 scripts keep testing the link itself. scpi() sends instrument-level commands.
"""

import re
import time

from ddsmath import freq_to_inc, hs_settings

CMD_PING, CMD_SET_INC, CMD_SEL_WAVE, CMD_LOAD_TABLE, CMD_RUN = 0x01, 0x02, 0x03, 0x04, 0x05
CMD_STOP, CMD_SET_DAC, CMD_SET_HS, CMD_LCD, CMD_STATUS = 0x06, 0x07, 0x08, 0x09, 0x0A

# After each command line the client sends "*OPC?;:SYST:ERR?". A failing line is cut short (its own queries never
# answer), so that second line's reply ("1;<code>,\"text\"") is what marks the end of the exchange.
_END = re.compile(r'^1;(-?\d+),"(.*)"$')


class LinkError(Exception):
    pass


def _open_serial(port):
    import serial

    s = serial.Serial(port, 115200, timeout=3)
    time.sleep(4)              # opening the port resets the ESP32; it homes the pots and starts Wi-Fi
    s.reset_input_buffer()
    return s


class DDS:
    def __init__(self, port: str, serial_factory=None):
        self.ser = (serial_factory or _open_serial)(port)
        self.scpi("*CLS")

    def scpi(self, line: str) -> str:
        """Send one SCPI line; return its reply ('' if none). Raises LinkError on an SCPI error or silence."""
        self.ser.write((line + "\n*OPC?;:SYST:ERR?\n").encode())
        reply = []
        while True:
            got = self.ser.readline().decode(errors="replace").strip()
            if not got:
                raise LinkError("no answer from the CYD to %r" % line)
            m = _END.match(got)
            if m:
                break
            reply.append(got)
        if m.group(1) != "0":
            raise LinkError("%s -> %s,%s" % (line, m.group(1), m.group(2)))
        return "\n".join(reply)

    def ping(self) -> str:
        """'<proto>,<fw major>,<fw minor>' from the ATmega16."""
        return self.scpi("DIAG:PING?")

    def link(self, cmd: int, payload: bytes = b"") -> tuple:
        reply = self.scpi('DIAG:LINK? "' + bytes([cmd]).hex().upper() + payload.hex().upper() + '"')
        parts = reply.split(",")
        if len(parts) != 2:
            raise LinkError("unexpected reply %r" % reply)
        return int(parts[0], 16), b"" if parts[1] == "-" else bytes.fromhex(parts[1])

    def _ok(self, cmd: int, payload: bytes = b"") -> bytes:
        status, data = self.link(cmd, payload)
        if status != 0:
            raise LinkError("command 0x%02X returned status %d" % (cmd, status))
        return data

    def set_freq(self, hz: float, sync: bool = False):
        self._ok(CMD_SET_INC, freq_to_inc(hz, 15 if sync else 10).to_bytes(4, "little"))

    def wave(self, i: int):
        self._ok(CMD_SEL_WAVE, bytes([i]))

    def load_table(self, table: bytes):
        if len(table) != 256:
            raise ValueError("table must be 256 bytes")
        for off in range(0, 256, 64):
            self._ok(CMD_LOAD_TABLE, bytes([off]) + table[off:off + 64])

    def run(self, sync: bool = False):
        self._ok(CMD_RUN, bytes([1 if sync else 0]))

    def stop(self, idle: int = 128):
        self._ok(CMD_STOP, bytes([idle]))

    def set_dac(self, v: int):
        self._ok(CMD_SET_DAC, bytes([v]))

    def set_hs(self, hz: float):
        """hz = 0 stops the HS output."""
        cs, ocr = (0, 0) if hz == 0 else hs_settings(hz)[:2]
        self._ok(CMD_SET_HS, bytes([cs]) + ocr.to_bytes(2, "little"))

    def lcd(self, row: int, text: str):
        self._ok(CMD_LCD, bytes([row]) + text.encode("ascii", "replace")[:16].ljust(16))

    def status(self) -> dict:
        d = self._ok(CMD_STATUS)
        return {
            "running": bool(d[0]),
            "mode": d[1],
            "inc": int.from_bytes(d[2:6], "little"),
            "link_errors": int.from_bytes(d[6:8], "little"),
            "wave_id": d[8],
        }

    def pot(self, which: str, pos: int):
        self.scpi("DIAG:POT %s,%d" % (which, pos))

    def pothome(self):
        self.scpi("DIAG:POTHOME")

    def abort_test(self):
        """Start a frame and abandon it mid-way (tests the AVR's timeout recovery)."""
        self.scpi("DIAG:LINKABORT")

    def info(self) -> int:
        """The CYD's count of failed link attempts since it booted."""
        return int(self.scpi("DIAG:INFO?"))
