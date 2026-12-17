from runlog import RunLog


def test_resume_after_truncated_line(tmp_path):
    path = tmp_path / "run.jsonl"
    log = RunLog(str(path))
    for i in range(3):
        log.record("p%d" % i, {"i": i})
    with open(path, "a") as f:
        f.write('{"key": "p3", "da')
    log = RunLog(str(path))
    assert all(log.done("p%d" % i) for i in range(3))
    assert not log.done("p3")
    assert len(log.points()) == 3
    log.record("p3", {"i": 3})
    assert [p["i"] for p in RunLog(str(path)).points()] == [0, 1, 2, 3]


def test_skip_counts_as_done_but_not_a_point(tmp_path):
    log = RunLog(str(tmp_path / "run.jsonl"))
    log.skip("p0", "scope overrange")
    assert log.done("p0")
    assert log.points() == []


def test_points_include_key(tmp_path):
    log = RunLog(str(tmp_path / "run.jsonl"))
    log.record("1kHz", {"freq": 1000.2})
    assert log.points() == [{"key": "1kHz", "freq": 1000.2}]
