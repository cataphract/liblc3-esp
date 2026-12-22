#!/usr/bin/env python3
"""Runs test_apps/h2_bench on an ESP32-H2 and fails if the mean cycles per frame, the heap (peak, stable use) or the
stack of a case are more than 2 % above bench_board_h2.json (the worst frame depends on interrupts and flash cache misses: it is printed, not judged).

    python test_apps/bench_board.py PORT BUILD_DIR [--update]

Flashes the build in BUILD_DIR, bootloader and partition table included. Needs a board and the ESP-IDF environment.
"""
import json
import os
import re
import subprocess
import sys
import tempfile
import time

import serial

HERE = os.path.dirname(os.path.abspath(__file__))
TIMEOUT_S = 150


def main():
    args = [a for a in sys.argv[1:] if a != "--update"]
    port, build = args
    subprocess.run([sys.executable, "-m", "esptool", "--chip", "esp32h2", "-p", port, "-b", "460800", "write_flash",
                    "@flash_args"], cwd=build, check=True, stdout=subprocess.DEVNULL)
    time.sleep(1)
    res = parse(read_run(port))
    for name, r in res.items():
        print(f"{name:18s} worst frame {r.pop('worst')} cycles")
    with tempfile.NamedTemporaryFile("w", suffix=".json") as f:
        json.dump(res, f, indent=1)
        f.flush()
        return subprocess.run([sys.executable, os.path.join(HERE, "../test/bench_check.py"),
                               os.path.join(HERE, "bench_board_h2.json"), f.name] + sys.argv[3:]).returncode


def read_run(port):
    """the lines of one complete run"""
    lines = None
    end = time.time() + TIMEOUT_S
    with serial.Serial(port, 115200, timeout=1) as s:
        while time.time() < end:
            line = s.readline().decode(errors="replace").strip()
            if "BENCH FAILED" in line or "Guru Meditation" in line or "abort()" in line:
                sys.exit(line)
            if "BENCH BEGIN" in line:
                lines = []
            elif "BENCH END" in line and lines is not None:
                return lines
            elif lines is not None:
                lines.append(line)
    sys.exit("no complete run received")


def parse(lines):
    rounds = {}
    for line in lines:
        m = re.search(r"BENCH (\S+) round \d+ frames \d+ mean (\d+) worst (\d+) hash (\w+) state \d+ "
                      r"stack (\d+) peak (\d+) stable (\d+)", line)
        if m:
            rounds.setdefault(m[1], []).append((int(m[2]), int(m[3]), m[4], int(m[5]), int(m[6]), int(m[7])))
    return {name: {"mean cycles": sum(x[0] for x in r) // len(r), "worst": max(x[1] for x in r), "stack": r[0][3],
                   "heap peak": r[0][4], "heap stable": r[0][5], "hash": r[0][2]}
            for name, r in rounds.items()}


if __name__ == "__main__":
    sys.exit(main())
