"""Writes cyd-dds-release.json, the manifest the CYD reads when the owner presses Check now (spec section 8).
It is attached to the GitHub release last, after the files it describes.

    python scripts/release_manifest.py --version 0.6.0 --avr-version 0.2 --out cyd-dds-release.json \\
        cyd-update.bin:cyd avr-firmware.bin:avr cyd-full.bin:cyd-full
"""

import argparse
import datetime
import hashlib
import json
import os
import re
import sys

_NAME = re.compile(r"^[A-Za-z0-9._-]{1,63}$")
_VER = re.compile(r"^\d+\.\d+\.\d+(-rc\d+)?$")
DEVICE_PARTS = ("cyd", "avr")


def build(version, tag, date, notes, avr_version, files):
    """files: [(path, part)]. Parts other than cyd/avr are listed too (for people); the device ignores them."""
    if not _VER.match(version):
        raise ValueError("version %r isn't x.y.z or x.y.z-rcN" % version)
    seen = set()
    out = []
    for path, part in files:
        name = os.path.basename(path)
        if not _NAME.match(name) or name in (".", ".."):
            raise ValueError("file name %r isn't allowed in a manifest" % name)
        if part in seen:
            raise ValueError("part %r is listed twice" % part)
        seen.add(part)
        with open(path, "rb") as f:
            data = f.read()
        out.append({"name": name, "size": len(data), "sha256": hashlib.sha256(data).hexdigest(), "part": part})
    return {"format": 1, "version": version, "tag": tag, "date": date, "notes": notes, "avr_version": avr_version,
            "files": out}


def dumps(m) -> str:
    return json.dumps(m, indent=1) + "\n"


def main(argv=None) -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--version", required=True)
    p.add_argument("--tag", help="default: v<version>")
    p.add_argument("--date", default=datetime.date.today().isoformat())
    p.add_argument("--notes", default="", help="URL of the release notes")
    p.add_argument("--avr-version", required=True, help="major.minor, as the AVR's PING reports it")
    p.add_argument("--out", required=True)
    p.add_argument("files", nargs="+", help="path:part")
    a = p.parse_args(argv)
    files = [tuple(f.rsplit(":", 1)) for f in a.files]
    m = build(a.version, a.tag or "v" + a.version, a.date, a.notes, a.avr_version, files)
    text = dumps(m)
    if len(text) > 4096:
        print("manifest is %d bytes; the CYD refuses more than 4096" % len(text), file=sys.stderr)
        return 1
    with open(a.out, "w") as f:
        f.write(text)
    print("wrote %s (%d files)" % (a.out, len(files)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
