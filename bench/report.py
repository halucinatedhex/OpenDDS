"""Shared pieces of the phase 1 run scripts: run directories, arguments, report.md and points.csv."""

import argparse
import csv
import glob
import os

from runlog import RunLog

RUNS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "runs")


def ppm(measured: float, expected: float) -> float:
    return round((measured - expected) / expected * 1e6, 3)


def default_port():
    """The CYD's CH340 shows up as /dev/cu.usbserial-<n>; n changes with the USB socket."""
    ports = sorted(glob.glob("/dev/cu.usbserial-*"))
    return ports[0] if ports else None


def parse_args(description: str, extra=None):
    """extra(parser) may add script-specific arguments."""
    p = argparse.ArgumentParser(description=description)
    p.add_argument("--run", required=True, help="run name; an existing run resumes where it stopped")
    p.add_argument("--port", default=default_port(), help="CYD serial port (default: first /dev/cu.usbserial-*)")
    p.add_argument("--scope", default=None, help="VISA resource (default: first Rigol found)")
    if extra:
        extra(p)
    return p.parse_args()


def open_run(name: str):
    run_dir = os.path.join(RUNS, name)
    os.makedirs(run_dir, exist_ok=True)
    return run_dir, RunLog(os.path.join(run_dir, "run.jsonl"))


def write_report(run_dir: str, title: str, columns: list, rows: list, summary: list):
    with open(os.path.join(run_dir, "points.csv"), "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=columns, extrasaction="ignore")
        w.writeheader()
        w.writerows(rows)
    lines = ["# " + title, ""] + ["- " + s for s in summary] + ["", "| " + " | ".join(columns) + " |",
                                                                  "|" + "---|" * len(columns)]
    lines += ["| " + " | ".join(str(r.get(c, "")) for c in columns) + " |" for r in rows]
    with open(os.path.join(run_dir, "report.md"), "w") as f:
        f.write("\n".join(lines) + "\n")
