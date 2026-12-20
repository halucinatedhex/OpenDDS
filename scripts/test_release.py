"""Tests for the release scripts and the workflows: .venv/bin/python -m pytest scripts"""

import hashlib
import json
import os
import re
import subprocess
import sys

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)

import check_versions  # noqa: E402
import release_manifest  # noqa: E402


def test_versions_read_from_the_real_files():
    v = check_versions.versions(ROOT)
    assert re.match(r"^\d+\.\d+\.\d+(-[a-z0-9]+)?$", v["cyd"]), v
    assert re.match(r"^\d+\.\d+$", v["avr"]), v


def _tree(tmp_path, cyd):
    (tmp_path / "cyd-firmware" / "lib" / "commands").mkdir(parents=True)
    (tmp_path / "cyd-firmware" / "lib" / "commands" / "version.h").write_text('#define CYD_VERSION "%s"\n' % cyd)
    (tmp_path / "avr-firmware" / "src").mkdir(parents=True)
    (tmp_path / "avr-firmware" / "src" / "proto.h").write_text("#define FW_MAJOR 0\n#define FW_MINOR 2\n")
    return str(tmp_path)


def test_tag_must_match(tmp_path, capsys):
    root = _tree(tmp_path, "0.6.0")
    assert check_versions.main(["--tag", "v0.6.0"], root) == 0
    assert check_versions.main(["--tag", "v99.0.0"], root) != 0
    assert "99.0.0" in capsys.readouterr().err
    dev = _tree(tmp_path / "dev", "0.6.0-dev")
    assert check_versions.main(["--tag", "v0.6.0"], dev) != 0     # a dev build is never released


def test_release_versions_are_well_formed():
    assert check_versions.release_version("v0.5.0") == "0.5.0"
    assert check_versions.release_version("v0.5.0-rc2") == "0.5.0-rc2"
    for bad in ("0.5.0", "v0.5", "v0.5.0-dev", "v0.5.0-beta"):
        assert check_versions.release_version(bad) is None


def test_manifest(tmp_path):
    cyd = tmp_path / "cyd-update.bin"
    cyd.write_bytes(os.urandom(5000))
    avr = tmp_path / "avr-firmware.bin"
    avr.write_bytes(os.urandom(4300))
    full = tmp_path / "cyd-full.bin"
    full.write_bytes(b"x" * 10)
    m = release_manifest.build("0.6.0", "v0.6.0", "2027-01-02", "https://github.com/o/r/releases/tag/v0.6.0", "0.2",
                               [(str(cyd), "cyd"), (str(avr), "avr"), (str(full), "cyd-full")])
    assert m["format"] == 1 and m["version"] == "0.6.0" and m["tag"] == "v0.6.0" and m["avr_version"] == "0.2"
    by_part = {f["part"]: f for f in m["files"]}
    assert by_part["cyd"]["sha256"] == hashlib.sha256(cyd.read_bytes()).hexdigest()
    assert by_part["cyd"]["size"] == 5000 and by_part["cyd"]["name"] == "cyd-update.bin"
    assert by_part["avr"]["size"] == 4300
    assert by_part["cyd-full"]["size"] == 10      # listed; the device ignores parts it doesn't use
    text = release_manifest.dumps(m)
    assert json.loads(text) == m and len(text) < 4096


def test_manifest_refuses_bad_input(tmp_path):
    f = tmp_path / "a b.bin"
    f.write_bytes(b"1")
    with pytest.raises(ValueError):
        release_manifest.build("0.6.0", "v0.6.0", "2027-01-02", "", "0.2", [(str(f), "cyd")])
    g = tmp_path / "ok.bin"
    g.write_bytes(b"1")
    with pytest.raises(ValueError):
        release_manifest.build("0.6", "v0.6", "2027-01-02", "", "0.2", [(str(g), "cyd")])
    with pytest.raises(ValueError):
        release_manifest.build("0.6.0", "v0.6.0", "2027-01-02", "", "0.2", [(str(g), "cyd"), (str(g), "cyd")])


def test_manifest_cli(tmp_path):
    f = tmp_path / "cyd-update.bin"
    f.write_bytes(b"abc")
    out = tmp_path / "m.json"
    r = subprocess.run([sys.executable, os.path.join(HERE, "release_manifest.py"), "--version", "0.6.0",
                        "--date", "2027-01-02", "--avr-version", "0.2", "--out", str(out), "%s:cyd" % f],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    m = json.loads(out.read_text())
    assert m["files"][0]["sha256"] == hashlib.sha256(b"abc").hexdigest() and m["tag"] == "v0.6.0"


def _workflow(name):
    with open(os.path.join(ROOT, ".github", "workflows", name)) as f:
        return f.read()


def test_ci_workflow_runs_every_suite():
    ci = _workflow("ci.yml")
    for needle in ("make -C avr-firmware test", "make -C avr-firmware all", "pio test -e native", "pio run -e cyd",
                   "pytest", "bench", "cyd-firmware/web/test", "scripts"):
        assert needle in ci, needle


def test_release_workflow_attaches_the_manifest_last():
    rel = _workflow("release.yml")
    assert "tags:" in rel and "v*" in rel
    assert "check_versions.py" in rel and "release_manifest.py" in rel
    assert "docs/releases/" in rel
    upload_bins = rel.find("cyd-update.bin")
    upload_manifest = rel.rfind("cyd-dds-release.json")
    assert 0 <= upload_bins < upload_manifest


def test_workflows_are_yaml():
    yaml = pytest.importorskip("yaml")
    for name in ("ci.yml", "release.yml"):
        doc = yaml.safe_load(_workflow(name))
        assert "jobs" in doc


def test_releases_attach_the_hardware_diagrams():
    rel = _workflow("release.yml")
    for name in ("hardware-wiring.svg", "hardware-schematic.svg"):
        assert name in rel
        assert os.path.exists(os.path.join(ROOT, "docs", "img", name))


def test_workflows_use_node24_actions():
    for wf in ("ci.yml", "release.yml"):
        text = _workflow(wf)
        assert "actions/checkout@v4" not in text and "actions/setup-python@v5" not in text
        assert "actions/cache@v4" not in text
