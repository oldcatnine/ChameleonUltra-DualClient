"""Create a reproducible ChameleonUltra application source tree."""

import argparse
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
UPSTREAM = "https://github.com/RfidResearchGroup/ChameleonUltra.git"
UPSTREAM_TAG = "v2.3.0"
UPSTREAM_COMMIT = "4e1a5b267b9ed33559e0e2c9dad61d61eaf64ba1"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path, nargs="?", default=ROOT / "build/upstream")
    parser.add_argument("--local-upstream", type=Path, help="use an existing upstream Git clone")
    args = parser.parse_args()
    destination = args.destination.resolve()
    if destination.exists():
        parser.error(f"destination already exists: {destination}")

    source = args.local_upstream.resolve().as_uri() if args.local_upstream else UPSTREAM
    destination.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        ["git", "clone", "--depth", "1", "--branch", UPSTREAM_TAG, source, str(destination)],
        check=True,
    )
    commit = subprocess.check_output(
        ["git", "rev-parse", "HEAD"], text=True, cwd=destination,
    ).strip()
    if commit != UPSTREAM_COMMIT:
        raise SystemExit(f"Unexpected upstream commit: {commit}")

    patch = ROOT / "patches/chameleon-v2.3.0.patch"
    subprocess.run(["git", "apply", "--check", str(patch)], check=True, cwd=destination)
    files = [path for path in (ROOT / "overlay").rglob("*") if path.is_file()]
    targets = [(path, destination / path.relative_to(ROOT / "overlay")) for path in files]
    if any(target.exists() for _, target in targets):
        raise SystemExit("An overlay file would overwrite an upstream file.")
    subprocess.run(["git", "apply", str(patch)], check=True, cwd=destination)
    for path, target in targets:
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(path, target)
    print(f"Prepared {UPSTREAM_TAG} + DualClient in {destination}")


if __name__ == "__main__":
    main()
