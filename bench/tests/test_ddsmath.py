import pytest

from ddsmath import freq_to_inc, hs_settings, inc_to_freq


def test_freq_to_inc_1khz():
    assert freq_to_inc(1000) == round(1000 * 10 * 2**32 / 16e6)


def test_round_trip_within_a_millihertz():
    assert abs(inc_to_freq(freq_to_inc(12345.678)) - 12345.678) < 0.001


def test_sync_loop_uses_15_cycles():
    assert freq_to_inc(1000, cycles=15) == round(1000 * 15 * 2**32 / 16e6)


@pytest.mark.parametrize("hz", [0, -1, 250001])
def test_freq_out_of_range(hz):
    with pytest.raises(ValueError):
        freq_to_inc(hz)


def test_hs_1khz():
    assert hs_settings(1000) == (1, 7999, 1000.0)


def test_hs_100hz_needs_prescaler_8():
    cs, ocr, actual = hs_settings(100)
    assert (cs, ocr, actual) == (2, 9999, 100.0)


@pytest.mark.parametrize("hz", [0, 0.1, 8e6 + 1])
def test_hs_out_of_range(hz):
    with pytest.raises(ValueError):
        hs_settings(hz)
