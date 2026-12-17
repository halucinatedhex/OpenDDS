import numpy as np

from phase1_shape import load_tables, shape_error


def test_tables_come_from_the_avr_source():
    t = load_tables()
    assert len(t) == 7 and all(len(x) == 256 for x in t)
    assert t[0][0] == 0x80 and max(t[0]) == 0xFF


def synth(table, freq, dt, n=600, gain=-0.02, offset=1.3, phase=37.4):
    """What the scope would see: table played at freq, scaled, shifted, started mid-period."""
    idx = (np.arange(n) * dt * freq * 256 + phase) % 256
    return offset + gain * np.asarray(table, float)[idx.astype(int)]


def test_matching_shape_scores_near_zero():
    sine = load_tables()[0]
    dt = 12 * 0.002 / 600            # 2 ms/div
    v = synth(sine, 100.0, dt)
    assert shape_error(v, dt, 100.0, sine) < 0.01


def test_wrong_shape_scores_high():
    tables = load_tables()
    dt = 12 * 0.002 / 600
    v = synth(tables[1], 100.0, dt)  # square played, compared against sine
    assert shape_error(v, dt, 100.0, tables[0]) > 0.1
