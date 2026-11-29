#!/usr/bin/env python3
"""The co-op table (docs/multiplayer.md "Co-op modes"): runs `d2k --coop-table` twice and checks that the
two results are identical (the analysis is deterministic) and equal to the checked-in assets/coop/missions.ini
(regenerate it with `d2k --coop-table assets/coop/missions.ini` after changing the analysis or the overrides).

    python3 tools/mission/coop_table_check.py BUILD/d2k [--data DIR] [--table assets/coop/missions.ini]

Exit 0 = pass. Also the ctest `coop_table` (when the game data is present)."""
import argparse
import difflib
import os
import subprocess
import sys
import tempfile


def generate(exe, data, out):
    cmd = [exe, "--coop-table", out]
    if data:
        cmd += ["--data", data]
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=600)
    if r.returncode != 0:
        sys.stderr.write(r.stderr[-2000:])
        raise SystemExit("d2k --coop-table failed (exit %d)" % r.returncode)
    with open(out, encoding="utf-8") as f:
        return f.read()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("exe")
    ap.add_argument("--data", default="")
    ap.add_argument("--table", default=os.path.join(os.path.dirname(__file__), "..", "..", "assets", "coop", "missions.ini"))
    a = ap.parse_args()
    exe = os.path.abspath(a.exe)
    with tempfile.TemporaryDirectory() as d:
        first = generate(exe, a.data, os.path.join(d, "a.ini"))
        second = generate(exe, a.data, os.path.join(d, "b.ini"))
    if first != second:
        print("FAIL: two runs of --coop-table differ (the analysis is not deterministic)")
        return 1
    with open(a.table, encoding="utf-8") as f:
        want = f.read()
    if first != want:
        print("FAIL: the analysis no longer gives %s:" % a.table)
        sys.stdout.writelines(difflib.unified_diff(want.splitlines(True), first.splitlines(True), "checked-in", "generated", n=1))
        return 1
    print("PASS: the co-op table is deterministic and matches %s (%d missions)" % (a.table, first.count("\n[")))
    return 0


if __name__ == "__main__":
    sys.exit(main())
