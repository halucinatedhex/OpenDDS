import numpy as np
import pytest

from rigol import Rigol, ScopeReadError


class FakeInst:
    def __init__(self, answers=None, raw=b"", scale="1", offset="0"):
        self.answers = list(answers or [])
        self.raw = raw
        self.scale, self.offset = scale, offset
        self.writes, self.queries = [], []
        self.closed = False

    def query(self, cmd):
        self.queries.append(cmd)
        if cmd.endswith(":SCAL?"):
            return self.scale
        if cmd.endswith(":OFFS?"):
            return self.offset
        a = self.answers.pop(0)
        if isinstance(a, Exception):
            raise a
        return a

    def write(self, cmd):
        self.writes.append(cmd)

    def read_raw(self):
        return self.raw

    def close(self):
        self.closed = True


def scope(inst, **kw):
    return Rigol(inst=inst, pace_s=0, **kw)


def test_rejects_overflow_then_accepts_agreeing_pair():
    inst = FakeInst(["9.9E37", "1.000e3", "1.000e3"])
    assert scope(inst).measure("FREQ", 1) == 1000.0
    assert inst.queries[0] == ":MEAS:FREQ? CHAN1"


def test_stars_raise_after_retries():
    inst = FakeInst(["****"] * 10)
    with pytest.raises(ScopeReadError):
        scope(inst, retries=3).measure("VPP", 2)
    assert len(inst.queries) == 3


def test_disagreeing_pair_is_retried():
    inst = FakeInst(["1.0", "1.5", "1.0", "1.0"])
    assert scope(inst).measure("VPP", 1) == 1.0
    assert len(inst.queries) == 4


def test_unknown_item_rejected():
    with pytest.raises(ValueError):
        scope(FakeInst()).measure("RISE", 1)


def test_two_timeouts_reopen_the_session():
    first = FakeInst([TimeoutError(), TimeoutError()])
    second = FakeInst(["5.0"])
    opened = []

    def opener():
        opened.append(1)
        return second

    s = Rigol(inst=first, pace_s=0, opener=opener)
    assert s.query(":MEAS:VPP? CHAN1") == "5.0"
    assert first.closed and opened == [1]


def test_query_gives_up_after_retries():
    inst = FakeInst([TimeoutError()] * 10)
    s = Rigol(inst=inst, pace_s=0, retries=3, opener=lambda: inst)
    with pytest.raises(ScopeReadError):
        s.query("*IDN?")


def test_capture_converts_raw_to_volts():
    data = bytes([125, 100, 150])
    inst = FakeInst(raw=b"#8" + b"%08d" % len(data) + data)
    v = scope(inst).capture(1, skip=0)
    np.testing.assert_allclose(v, [0.0, 1.0, -1.0])
    assert ":WAV:POIN:MODE NOR" in inst.writes
    assert ":WAV:DATA? CHAN1" in inst.writes


def test_capture_applies_scale_and_offset():
    inst = FakeInst(raw=b"#800000001" + bytes([125]), scale="0.5", offset="1.0")
    # offset 1 V at 0.5 V/div shifts the screen centre by 2 div = 50 counts
    np.testing.assert_allclose(scope(inst).capture(2, skip=0), [-1.0])


def test_fit_spans_about_6_divisions_and_2_to_5_periods():
    inst = FakeInst()
    vdiv, tdiv = scope(inst).fit(1, expected_vpp=5.0, freq_hz=1000)
    assert 2.4 <= 5.0 / vdiv <= 6.0
    assert 2 <= 12 * tdiv * 1000 <= 5
    assert ":CHAN1:SCAL 1" in inst.writes


def test_numbers_are_sent_without_exponents():
    # the DS1052E silently ignores '2e-05'; it needs '0.00002'
    inst = FakeInst()
    scope(inst).fit(1, expected_vpp=0.05, freq_hz=10000, offset=-0.0001)
    assert ":TIM:SCAL 0.00002" in inst.writes
    assert ":CHAN1:SCAL 0.01" in inst.writes
    assert ":CHAN1:OFFS -0.0001" in inst.writes
    assert not any("e-" in w or "e+" in w for w in inst.writes)


def test_setup_restarts_averaging():
    # switching to NORM and back empties the average, so no sweeps from the previous signal survive
    inst = FakeInst()
    scope(inst).setup(1, 1.0, 0.002, avg=16)
    i = inst.writes.index(":ACQ:TYPE AVER")
    assert ":ACQ:TYPE NORM" in inst.writes[:i]


def test_capture_drops_the_bad_leading_points_by_default():
    # the DS1052E's first ~45 points are wrong (found at the bench); capture() drops 50
    data = bytes([0] * 50 + [125] * 540)
    inst = FakeInst(raw=b"#800000600" + data)
    v = scope(inst).capture(1)
    assert len(v) == 540
    np.testing.assert_allclose(v, 0.0)


def test_trigger_on_another_channel():
    inst = FakeInst()
    scope(inst).fit(1, 5.0, 100, trig_ch=2)
    assert ":TRIG:EDGE:SOUR CHAN2" in inst.writes
    assert ":TRIG:EDGE:SOUR CHAN1" not in inst.writes
