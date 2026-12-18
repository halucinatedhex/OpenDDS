"""Rigol DS1052E over USBTMC (pyvisa-py), with pacing, retries and sanity checks.

The DS1052E drops commands sent too quickly and sometimes answers a measurement with '****' or 9.9E37,
so every query is paced, every measurement is read twice and must agree, and a session that times out
twice in a row is reopened.
"""

import math
import time

import numpy as np

RIGOL_PREFIX = "USB0::6833::1416"
ITEMS = ("FREQ", "VPP", "VMAX", "VMIN", "VAV")
STEPS_125 = (1, 2, 5)
# The DS1052E's first ~45 waveform points are wrong: shape errors fall from ~2.4 % to ~0.6 % once they are
# dropped, and stop changing after about 45 (measured on sine, triangle and sawtooths, 2026-12-17).
CAPTURE_SKIP = 50


class ScopeReadError(Exception):
    pass


def _comm_errors():
    errs = [TimeoutError, OSError]
    try:
        from pyvisa.errors import VisaIOError

        errs.append(VisaIOError)
    except ImportError:
        pass
    return tuple(errs)


COMM_ERRORS = _comm_errors()


def num(x: float) -> str:
    """Plain decimal: the DS1052E silently ignores exponent notation such as '2e-05'."""
    text = ("%.9f" % x).rstrip("0").rstrip(".")
    return "0" if text in ("", "-0") else text


def nice_ge(x: float) -> float:
    """Smallest 1-2-5 value >= x."""
    exp = math.floor(math.log10(x))
    for e in (exp, exp + 1):
        for m in STEPS_125:
            v = m * 10.0**e
            if v >= x * (1 - 1e-9):
                return float("%.3g" % v)
    raise AssertionError("unreachable")


class Rigol:
    def __init__(self, resource: str = None, inst=None, pace_s=0.1, retries=3, opener=None):
        self.resource = resource
        self.pace_s = pace_s
        self.retries = retries
        self._opener = opener or self._visa_open
        self.inst = inst if inst is not None else self._opener()

    def _visa_open(self):
        import pyvisa

        rm = pyvisa.ResourceManager("@py")
        name = self.resource
        if name is None:
            found = [r for r in rm.list_resources() if r.startswith(RIGOL_PREFIX)]
            if not found:
                raise ScopeReadError("no Rigol found (looking for %s...)" % RIGOL_PREFIX)
            name = found[0]
        inst = rm.open_resource(name)
        inst.timeout = 3000
        return inst

    def _reopen(self):
        try:
            self.inst.close()
        except Exception:
            pass
        self.inst = self._opener()

    def write(self, cmd: str):
        time.sleep(self.pace_s)
        self.inst.write(cmd)

    def query(self, cmd: str) -> str:
        timeouts = 0
        for _ in range(self.retries):
            time.sleep(self.pace_s)
            try:
                return self.inst.query(cmd).strip()
            except COMM_ERRORS:
                timeouts += 1
                if timeouts >= 2:
                    self._reopen()
                    timeouts = 0
        raise ScopeReadError("%s: no answer after %d attempts" % (cmd, self.retries))

    def _read_value(self, cmd: str):
        text = self.query(cmd)
        try:
            v = float(text)
        except ValueError:
            return None
        if math.isnan(v) or abs(v) >= 9.9e37:
            return None
        return v

    def measure(self, item: str, ch: int, abs_tol: float = 0.0) -> float:
        """Read twice; the readings must agree within 2 % (or abs_tol, for values near zero)."""
        if item not in ITEMS:
            raise ValueError("measure item must be one of %s" % (ITEMS,))
        cmd = ":MEAS:%s? CHAN%d" % (item, ch)
        last = None
        for _ in range(self.retries):
            a = self._read_value(cmd)
            if a is None:
                last = "invalid reading"
                continue
            b = self._read_value(cmd)
            if b is None:
                last = "invalid reading"
                continue
            if abs(a - b) <= max(0.02 * max(abs(a), abs(b)), abs_tol):
                return b
            last = "readings disagree: %g vs %g" % (a, b)
        raise ScopeReadError("%s: %s after %d attempts" % (cmd, last, self.retries))

    def setup(self, ch: int, vdiv: float, tdiv: float, offset: float = 0.0, avg: int = 16, trig_ch: int = None):
        self.write(":CHAN%d:DISP ON" % ch)
        self.write(":CHAN%d:SCAL %s" % (ch, num(vdiv)))
        self.write(":CHAN%d:OFFS %s" % (ch, num(offset)))
        self.write(":TIM:SCAL %s" % num(tdiv))
        self.write(":ACQ:TYPE NORM")          # also empties any running average
        if avg > 1:
            self.write(":ACQ:TYPE AVER")
            self.write(":ACQ:AVER %d" % avg)
        self.write(":TRIG:EDGE:SOUR CHAN%d" % (trig_ch or ch))
        self.write(":TRIG%50")

    def fit(self, ch: int, expected_vpp: float, freq_hz: float, offset: float = 0.0, avg: int = 16,
            trig_ch: int = None) -> tuple:
        """Signal about 6 of 8 divisions tall and 2-5 periods across the 12 horizontal divisions."""
        vdiv = min(max(nice_ge(expected_vpp / 6), 0.002), 10.0)
        tdiv = nice_ge(2 / (12 * freq_hz))
        self.setup(ch, vdiv, tdiv, offset, avg, trig_ch)
        return vdiv, tdiv

    def capture(self, ch: int, skip: int = CAPTURE_SKIP) -> np.ndarray:
        """Screen waveform in volts (normal mode), without the first `skip` points. Points are 12*tdiv/600 apart."""
        vdiv = float(self.query(":CHAN%d:SCAL?" % ch))
        offset = float(self.query(":CHAN%d:OFFS?" % ch))
        self.write(":WAV:POIN:MODE NOR")
        self.write(":WAV:DATA? CHAN%d" % ch)
        raw = self.inst.read_raw()
        # The DS1052E (fw 00.02.06) sends '#800000600' and then only 590 points: 600 bytes in all. The points
        # are still 12*tdiv/600 apart (checked at the bench: 250 points per 1 ms period at 0.2 ms/div).
        if raw[:1] == b"#":
            n = int(raw[1:2])
            length = int(raw[2:2 + n])
            raw = raw[2 + n:2 + n + length]
        data = np.frombuffer(raw, dtype=np.uint8).astype(float)[skip:]
        return ((255 - data) - 130 - offset / vdiv * 25) / 25 * vdiv
