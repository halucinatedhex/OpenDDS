import random

from phase3_scpi import ERRORS, ROUND_TRIPS, random_command


def test_random_commands_stay_inside_the_limits():
    rng = random.Random(1)
    for _ in range(2000):
        cmd, q, ok = random_command(rng)
        if cmd.startswith("VOLT"):
            v = float(cmd.split(";")[1].split()[1])
            o = float(cmd.split(";")[2].split()[1])
            assert 0 <= v <= 10 and abs(o) + v / 2 <= 5
            assert abs(o) <= 2.0 * v / 5          # reachable by the offset pot at that gain (|o| <= 2.5G)
            assert ok("%g;%g" % (v, o))
        if cmd.startswith("FREQ"):
            f = float(cmd.split()[1])
            assert 0.01 <= f <= 250000
            assert ok("%.10g" % f)


def test_tables_are_well_formed():
    assert all(q for _, q, _ in ROUND_TRIPS)
    assert all(code < 0 for _, code in ERRORS)
