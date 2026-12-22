#!/usr/bin/env python3
"""Check both the Android terrain path and the outcome of the whole game run.

CTest's PASS_REGULAR_EXPRESSION ignores a failing exit status after a match.
"""
from pathlib import Path
import re
import subprocess
import sys


def main(args):
    shot = Path(args[args.index("--screenshot") + 1])
    if shot.is_file():
        shot.unlink()  # A previous test run cannot satisfy this check.
    run = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    log = run.stdout.decode("utf-8", errors="replace")
    sys.stdout.buffer.write(run.stdout)
    if run.returncode:
        sys.exit(f"Game exited with status {run.returncode}")
    if not shot.is_file() or not shot.stat().st_size:
        sys.exit("No terrain screenshot was saved")
    if re.search(r"AddressSanitizer|The game stopped|Screenshot failed|GPU failure|"
                 r"device lost|chunk texture failed|detail tiles off", log, re.I):
        sys.exit("Terrain rendering failed")
    if not re.search(r"chunks of 512 px .*32 px per cell, 1x MSAA|using the tiles", log):
        sys.exit("Expected Android terrain or the tile fallback")


if __name__ == "__main__":
    main(sys.argv[1:])
