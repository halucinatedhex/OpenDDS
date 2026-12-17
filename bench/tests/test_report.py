import csv

from report import ppm, write_report


def test_ppm():
    assert ppm(1000.05, 1000.0) == 50.0


def test_write_report(tmp_path):
    rows = [{"key": "a", "hz": 1.5}, {"key": "b", "hz": 2.0}]
    write_report(str(tmp_path), "Frequency", ["key", "hz"], rows, ["median offset: 12 ppm"])
    with open(tmp_path / "points.csv") as f:
        assert list(csv.DictReader(f)) == [{"key": "a", "hz": "1.5"}, {"key": "b", "hz": "2.0"}]
    md = (tmp_path / "report.md").read_text()
    assert md.startswith("# Frequency")
    assert "- median offset: 12 ppm" in md
    assert "| key | hz |" in md and "| b | 2.0 |" in md
