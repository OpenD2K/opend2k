#!/usr/bin/env python3
"""An interrupted first upload must not change the terrain after Restart mission."""
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def sample(path):
    # SDL_SaveBMP, 24 or 32 bit. Use a central field away from the sidebar and pointer.
    data = path.read_bytes()
    offset, = struct.unpack_from("<I", data, 10)
    w, h, _, bpp = struct.unpack_from("<iiHH", data, 18)
    if data[:2] != b"BM" or bpp not in (24, 32) or w <= 0 or not h:
        sys.exit("Unexpected terrain screenshot format")
    pitch = ((w * bpp + 31) // 32) * 4
    if len(data) < offset + pitch * abs(h):
        sys.exit("Incomplete terrain screenshot")
    return bytes(data[offset + y * pitch + x * (bpp // 8) + c]
                 for y in range(abs(h) // 4, abs(h) * 3 // 4, 4)
                 for x in range(w // 4, w // 2, 4) for c in range(3))


def run(args, folder, fail):
    shot = folder / ("retry.bmp" if fail else "normal.bmp")
    env = dict(os.environ, D2K_TEST_RESTART="4", D2K_PREF_DIR=str(folder) + os.sep)
    if fail:
        env["D2K_GPU_FAIL"] = "submit:1"
    result = subprocess.run([*args, "--screenshot", str(shot)], env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    log = result.stdout.decode("utf-8", errors="replace")
    if result.returncode or "Restarting H5V1.MAP" not in log:
        sys.exit(log)
    if "using the tiles" in log and not fail:
        sys.exit(77)  # No GPU renderer on this host.
    if ("D2K_GPU_FAIL: simulated failure" in log) != fail or "chunks of 512 px" not in log:
        sys.exit(log)
    return sample(shot)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        a = run(sys.argv[1:], Path(tmp), False)
        b = run(sys.argv[1:], Path(tmp), True)
        if not a or len(a) != len(b):
            sys.exit("Terrain screenshot sizes differ")
        # Leave room for non-deterministic animation in the view.
        diff = sum(abs(x - y) for x, y in zip(a, b)) / len(a)
        print(f"Mean change after failed upload and restart = {diff:.2f} / 255")
        if diff > 5:
            sys.exit("Ground did not recover after restart")
