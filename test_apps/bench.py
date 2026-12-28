#!/usr/bin/env python3
"""Runs test_apps/bench on a board, or its ESP32-S3 build in Espressif's QEMU, and fails if

  * the output of a case is not that of the C code of the codec on this machine (bench/host_hashes.c), or
  * a figure is more than 2 % above the baseline (test/bench_check.py):
      board: mean cycles per frame, heap (peak, stable use) and stack, bench_board_<chip>.json. The worst frame depends on
             interrupts and flash cache misses: it is printed, not judged.
      QEMU:  instructions per frame, mean and worst, and heap, bench_qemu_<chip>_idf<version>.json.

    python test_apps/bench.py PORT|qemu BUILD_DIR [--update]

--update writes the figures to the baseline. BUILD_DIR is a build of test_apps/bench, for QEMU with sdkconfig.qemu. A board
is flashed, bootloader and partition table included. Needs the ESP-IDF environment and gcc, and qemu-system-xtensa for QEMU.
"""
import json
import os
import re
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
TIMEOUT_S = 300
FAILURES = ("BENCH FAILED", "Guru Meditation", "abort()", "assert failed")

# -icount shift=2: an instruction takes 4 ns, and the cycle counter of the emulated ESP32-S3 runs at 40 MHz
QEMU_INSTRUCTIONS_PER_CYCLE = 1000 / 40 / 4


def main():
    sys.stdout.reconfigure(line_buffering=True)     # in order with the output of the programs it runs
    update = [a for a in sys.argv[1:] if a == "--update"]
    target, build = [a for a in sys.argv[1:] if a != "--update"]
    with open(os.path.join(build, "flasher_args.json")) as f:
        chip = json.load(f)["extra_esptool_args"]["chip"]
    lines = run_qemu(chip, build) if target == "qemu" else run_board(chip, target, build)

    failures = check_output(lines)
    if target == "qemu":
        figures, baseline = qemu_figures(parse(lines)), f"bench_qemu_{chip}_idf{os.environ['ESP_IDF_VERSION']}.json"
    else:
        figures, baseline = board_figures(parse(lines)), f"bench_board_{chip}.json"
    with tempfile.NamedTemporaryFile("w", suffix=".json") as f:
        json.dump(figures, f, indent=1)
        f.flush()
        failures += subprocess.run([sys.executable, os.path.join(ROOT, "test/bench_check.py"),
                                    os.path.join(HERE, baseline), f.name] + update).returncode
    return 1 if failures else 0


def run_board(chip, port, build):
    import serial
    subprocess.run([sys.executable, "-m", "esptool", "--chip", chip, "-p", port, "-b", "460800", "write_flash",
                    "@flash_args"], cwd=build, check=True, stdout=subprocess.DEVNULL)
    time.sleep(1)
    with serial.Serial(port, 115200, timeout=1) as s:
        return read_run(s.readline)


def run_qemu(chip, build):
    with tempfile.TemporaryDirectory() as tmp:
        flash, out = os.path.join(tmp, "flash.bin"), os.path.join(tmp, "out.txt")
        subprocess.run([sys.executable, "-m", "esptool", "--chip", chip, "merge_bin", "--fill-flash-size", "4MB", "-o",
                        flash, "@flash_args"], cwd=build, check=True, stdout=subprocess.DEVNULL)
        open(out, "w").close()
        qemu = subprocess.Popen(["qemu-system-xtensa", "-M", chip, "-icount", "shift=2", "-display", "none", "-monitor",
                                 "none", "-serial", "file:" + out, "-drive", f"file={flash},if=mtd,format=raw"],
                                stdin=subprocess.DEVNULL)
        try:
            with open(out, "rb") as f:
                return read_run(lambda: f.readline() or (qemu.poll() is None and time.sleep(0.2)) or b"")
        finally:
            qemu.kill()


def read_run(readline):
    """the lines of one complete run"""
    lines, part, end = None, b"", time.time() + TIMEOUT_S
    while time.time() < end:
        part += readline()
        if not part.endswith(b"\n"):
            continue
        line, part = part.decode(errors="replace").strip(), b""
        if any(f in line for f in FAILURES):
            sys.exit(line)
        if "BENCH BEGIN" in line:
            lines = []
        elif "BENCH END" in line and lines is not None:
            return lines
        elif lines is not None:
            lines.append(line)
    sys.exit("no complete run received")


def check_output(lines):
    """the count of failures"""
    with tempfile.TemporaryDirectory() as tmp:
        src = os.path.join(ROOT, "liblc3/src")
        subprocess.run(["gcc", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-DLC3_PLUS=0", "-DLC3_PLUS_HR=0", "-DLC3_REFERENCE_PATHS=0",
                        "-I" + os.path.join(ROOT, "liblc3/include"), "-I" + src, "-o", tmp + "/h",
                        os.path.join(HERE, "bench/host_hashes.c"), os.path.join(HERE, "bench/main/synth.c")]
                       + [os.path.join(src, f) for f in sorted(os.listdir(src)) if f.endswith(".c")] + ["-lm"], check=True)
        want = subprocess.run([tmp + "/h", os.path.join(ROOT, "test/bench_data")], check=True, capture_output=True,
                              text=True).stdout
    want = dict(line.split() for line in want.splitlines())
    got = {}
    for line in lines:
        m = re.search(r"(?:BENCH|SYNTH) (\S+) .*?hash (\w+)", line)
        if m:
            got.setdefault(m[1], set()).add(m[2])

    failures = 0
    for name in sorted(want.keys() | got.keys()):
        if got.get(name) != {want.get(name)}:
            print(f"{name}: output {got.get(name)}, that of the C code is {want.get(name)}  FAIL")
            failures += 1
    for line in lines:
        m = re.search(r"CLOBBER interruptions (\d+) damaged (\d+)", line)
        if m:
            bad = m[1] == "0" or m[2] != "0"
            print(line + ("  FAIL" if bad else ""))
            failures += bad
    print(f"OUTPUT OF {len(want)} CASES: {'FAIL' if failures else 'equal to that of the C code'}")
    return failures


def parse(lines):
    """the rounds of each recording"""
    rounds = {}
    for line in lines:
        m = re.search(r"BENCH (\S+) round \d+ frames \d+ mean (\d+) worst (\d+) hash \w+ state \d+ "
                      r"stack (\d+) peak (\d+) stable (\d+)", line)
        if m:
            rounds.setdefault(m[1], []).append(dict(zip(("mean", "worst", "stack", "peak", "stable"), map(int, m.groups()[1:]))))
    return rounds


def board_figures(rounds):
    for name, r in rounds.items():
        print(f"{name:18s} worst frame {max(x['worst'] for x in r)} cycles")
    return {name: {"mean cycles": sum(x["mean"] for x in r) // len(r), "stack": r[0]["stack"],
                   "heap peak": r[0]["peak"], "heap stable": r[0]["stable"]} for name, r in rounds.items()}


def qemu_figures(rounds):
    """without the stack: how deep an interrupt finds it is chance"""
    k = QEMU_INSTRUCTIONS_PER_CYCLE
    return {name: {"mean instructions": round(k * r[-1]["mean"]), "worst instructions": round(k * r[-1]["worst"]),
                   "heap peak": r[0]["peak"], "heap stable": r[0]["stable"]} for name, r in rounds.items()}


if __name__ == "__main__":
    sys.exit(main())
