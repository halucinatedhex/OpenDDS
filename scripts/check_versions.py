"""One version for the whole project: the CYD's CYD_VERSION must equal the release tag (without its 'v').
The AVR firmware keeps its own major.minor (what PING reports), carried in the manifest as avr_version.

    python scripts/check_versions.py --tag v0.6.0      exit 0 if they agree
    python scripts/check_versions.py                   print the versions
"""

import argparse
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
_REL = re.compile(r"^v(\d+\.\d+\.\d+(?:-rc\d+)?)$")


def versions(root: str = ROOT) -> dict:
    with open(os.path.join(root, "cyd-firmware", "lib", "commands", "version.h")) as f:
        cyd = re.search(r'#define CYD_VERSION "([^"]+)"', f.read()).group(1)
    with open(os.path.join(root, "avr-firmware", "src", "proto.h")) as f:
        t = f.read()
    major = re.search(r"#define FW_MAJOR\s+(\d+)", t).group(1)
    minor = re.search(r"#define FW_MINOR\s+(\d+)", t).group(1)
    return {"cyd": cyd, "avr": "%s.%s" % (major, minor)}


def release_version(tag: str):
    """'v0.6.0' -> '0.6.0', 'v0.6.0-rc2' -> '0.6.0-rc2'; anything else (dev builds included) -> None."""
    m = _REL.match(tag)
    return m.group(1) if m else None


def main(argv=None, root: str = ROOT) -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--tag")
    a = p.parse_args(argv)
    v = versions(root)
    if not a.tag:
        print("cyd %s, avr %s" % (v["cyd"], v["avr"]))
        return 0
    want = release_version(a.tag)
    if want is None:
        print("tag %r is not a release tag (vX.Y.Z or vX.Y.Z-rcN)" % a.tag, file=sys.stderr)
        return 1
    if v["cyd"] != want:
        print("CYD_VERSION is %s but the tag says %s: update cyd-firmware/lib/commands/version.h" % (v["cyd"], want),
              file=sys.stderr)
        return 1
    print("versions agree: %s (avr %s)" % (want, v["avr"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
