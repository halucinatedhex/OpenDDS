"""DDS and HS-timer arithmetic for the ATmega16 at 16 MHz.

DDS: f = inc * F_CPU / (cycles * 2**32), cycles = 10 (plain loop) or 15 (loop with sync output).
HS:  f = F_CPU / (2 * N * (ocr + 1)), N = 1, 8, 64, 256, 1024 for cs = 1..5 (Timer1 CTC, toggle OC1A).
"""

F_CPU = 16e6
MAX_DDS_HZ = 250000
PRESCALERS = {1: 1, 2: 8, 3: 64, 4: 256, 5: 1024}
HS_MIN_HZ = F_CPU / (2 * 1024 * 65536)   # ~0.119 Hz
HS_MAX_HZ = F_CPU / 2                    # 8 MHz


def freq_to_inc(hz: float, cycles: int = 10) -> int:
    if not 0 < hz <= MAX_DDS_HZ:
        raise ValueError("DDS frequency must be in (0, %d] Hz, got %r" % (MAX_DDS_HZ, hz))
    return round(hz * cycles * 2**32 / F_CPU)


def inc_to_freq(inc: int, cycles: int = 10) -> float:
    return inc * F_CPU / (cycles * 2**32)


def hs_settings(hz: float) -> tuple:
    """(cs, ocr, actual_hz) using the smallest prescaler whose ocr fits in 16 bits."""
    if HS_MIN_HZ <= hz <= HS_MAX_HZ:
        for cs, n in PRESCALERS.items():
            ocr = round(F_CPU / (2 * n * hz)) - 1
            if 0 <= ocr <= 65535:
                return cs, ocr, F_CPU / (2 * n * (ocr + 1))
    raise ValueError("HS frequency %r Hz is outside %.3f Hz .. %g Hz" % (hz, HS_MIN_HZ, HS_MAX_HZ))
