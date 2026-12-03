"""Compile and run the two on-host C protocol tests."""

import argparse
import os
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] / "overlay/firmware"
DEFAULT_UPSTREAM = ROOT.parents[1] / "build/upstream"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="cc", help="path to a host C compiler")
    parser.add_argument("--upstream", type=Path, default=DEFAULT_UPSTREAM)
    args = parser.parse_args()
    sources = ROOT / "application/src"
    headers = args.upstream / "firmware/application/src"
    if not (headers / "app_status.h").is_file():
        parser.error("run tools/prepare_source.py first or pass --upstream")
    with tempfile.TemporaryDirectory(prefix="dualclient-host-") as temporary:
        for test, module in (("sky_badge_protocol", "sky_badge"), ("sky_labels", "sky_labels")):
            output = Path(temporary) / (test + (".exe" if os.name == "nt" else ""))
            subprocess.run(
                [args.cc, "-Wall", "-I", str(sources), "-I", str(headers),
                 str(ROOT / "tests" / f"{test}_test.c"),
                 str(sources / f"{module}.c"), "-o", str(output)],
                check=True,
            )
            subprocess.run([str(output)], check=True)


if __name__ == "__main__":
    main()
