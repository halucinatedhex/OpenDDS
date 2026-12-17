from phase1_soak import soak_cycle


class FakeDDS:
    def __init__(self, inc_offset=0, running=True):
        self.inc = None
        self.inc_offset, self.running_ = inc_offset, running

    def ping(self):
        return "OK DDS proto=1 fw=0.1"

    def link(self, cmd, payload=b""):
        if cmd == 0x02:
            self.inc = int.from_bytes(payload, "little")
        return 0, b""

    def run(self, sync=False):
        pass

    def status(self):
        return {"running": self.running_, "mode": 0, "inc": self.inc + self.inc_offset, "link_errors": 0, "wave_id": 0}


def test_good_cycle_returns_none():
    assert soak_cycle(FakeDDS(), 12345) is None


def test_inc_mismatch_is_reported():
    assert "inc" in soak_cycle(FakeDDS(inc_offset=1), 12345)


def test_not_running_is_reported():
    assert "running" in soak_cycle(FakeDDS(running=False), 12345)
