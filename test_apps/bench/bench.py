#!/usr/bin/env python3
"""Builds the app of this directory and judges the codec, by the same steps for every chip.

    bench.py build CHIP [--update]
        Builds every variant, with the warnings of the library as errors, and checks where the code of every frame is placed
        and the memory that the library takes. Runs nothing. Baseline: baseline/CHIP-build-idf<version>.json.

    bench.py qemu CHIP [--update]
        Builds the variants of EMULATED and runs them in Espressif's QEMU, which has the esp32c3 and the esp32s3: the output
        must be that of the C code on this machine; instructions per frame, heap and stack are judged.
        Baseline: baseline/CHIP-qemu-idf<version>.json.

    bench.py board CHIP PORT [VARIANT] [--update]
        Builds a variant ("default" if not given), flashes it, bootloader and partition table included, and runs it on the
        board: output as above, cycles per frame, heap and stack. Baseline: baseline/CHIP-board.json, for the default
        variant only. The figures of the others are printed.

A figure fails when it is above its baseline by more than LIMITS. --update writes the figures to the baseline instead.
Needs the ESP-IDF environment (version 5.5.6 or 6.1.1 for the baselines of `build` and `qemu`), and gcc for the last two.
BUILD_DIR: where the builds go, default build/ in this directory.
"""
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
import time

APP = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(APP))
BUILD = os.environ.get("BUILD_DIR", os.path.join(APP, "build"))

RISCV, XTENSA = "riscv32-esp-elf", "xtensa-esp32s3-elf"
FLASH = "42"        # the first digits of the addresses of code in flash, on all of these chips
CHIPS = {           # toolchain, first digits of the addresses in internal RAM, emulator
    "esp32c3": (RISCV, ("4037", "4038", "4039", "403a", "403b", "403c", "403d"), "qemu-system-riscv32"),
    "esp32c6": (RISCV, ("4080", "4081", "4082", "4083", "4084", "4085", "4086", "4087"), None),
    "esp32h2": (RISCV, ("4080", "4081", "4082", "4083", "4084"), None),
    "esp32s3": (XTENSA, ("4037", "4038", "4039", "403a", "403b", "403c", "403d"), "qemu-system-xtensa"),
}

# the code of every frame: functions that stand for each part, and those that it has only with the Xtensa vector code
CODE = {
    "ENCODER": ["lc3_encode", "lc3_mdct_forward_fx_q4", "lc3_spec_encode_fx", "lc3_tns_analyze_fx"],
    "LTPF": ["lc3_ltpf_analyse_fx", "detect_pitch_fx"],
    "DECODER": ["lc3_spec_decode_fx", "lc3_mdct_inverse_fx", "lc3_ltpf_synthesize_fx"],
}
VECTOR_CODE = {
    "ENCODER": ["lc3_xt_fft5", "lc3_xt_quantize", "lc3_xt_dct16", "lc3_xt_attdet_energy", "lc3_xt_lattice_4", "lc3_xt_correlate"],
    "LTPF": ["lc3_xt_resample"],
    "DECODER": ["lc3_xt_spec_pairs", "lc3_xt_shape", "lc3_xt_ltpf_kernel"],
}
VARIANTS = {        # sdkconfig.<variant>; the parts in internal RAM, the parts in flash
    "default": (["ENCODER"], ["LTPF", "DECODER"]),
    "iram": (["ENCODER", "LTPF", "DECODER"], []),
    "noltpf": (["ENCODER"], ["DECODER"]),
    "encoder": (["ENCODER"], ["LTPF"]),
    "decoder": ([], ["DECODER"]),
    "float": (["ENCODER"], ["LTPF", "DECODER"]),
}
EMULATED = ("default", "noltpf")

LIMITS = {"flash": 5.0, "stack": 8.0}   # percent; every other figure: 2. The stack holds an interrupt, or not: up to 192 bytes
FAILURES = ("BENCH FAILED", "Guru Meditation", "abort()", "assert failed")
TIMEOUT_S = 600


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    for name, chips in (("build", CHIPS), ("qemu", [c for c in CHIPS if CHIPS[c][2]]), ("board", CHIPS)):
        p = commands.add_parser(name)
        p.add_argument("chip", choices=list(chips))
        if name == "board":
            p.add_argument("port")
            p.add_argument("variant", nargs="?", default="default", choices=list(VARIANTS))
        p.add_argument("--update", action="store_true")
    args = parser.parse_args()
    sys.stdout.reconfigure(line_buffering=True)
    if args.command == "build":
        done, failures = "built, not run", build_all(args.chip, args.update)
    elif args.command == "qemu":
        done, failures = "run in QEMU", run_in_qemu(args.chip, args.update)
    else:
        done, failures = "run on the board", run_on_board(args.chip, args.port, args.variant, args.update)
    print(f"RESULT, {args.chip} {done}: " + (f"FAIL ({failures})" if failures else "PASS"))
    return 1 if failures else 0


def build_all(chip, update):
    failures, figures = 0, {}
    for variant in VARIANTS:
        directory = build(chip, variant)
        failures += check_placement(chip, variant, directory)
        figures[variant] = library_sizes(os.path.join(directory, "bench.map"))
    return failures + judge(figures, f"{chip}-build-idf{os.environ['ESP_IDF_VERSION']}", update)


def run_in_qemu(chip, update):
    failures, figures = 0, {}
    for variant in EMULATED:
        directory = build(chip, variant)
        print(f"{chip}, {variant}: running in {CHIPS[chip][2]}")
        scale, lines = emulate(chip, directory)
        failures += check_output(lines, variant)
        for case, r in recordings(lines).items():
            figures[f"{variant} {case}"] = {"instructions, mean": round(r["mean"] * scale),
                                            "instructions, worst": round(r["worst"] * scale), **memory(r)}
    return failures + judge(figures, f"{chip}-qemu-idf{os.environ['ESP_IDF_VERSION']}", update)


def run_on_board(chip, port, variant, update):
    directory = build(chip, variant)
    print(f"{chip}, {variant}: flashing and running on the board at {port}")
    lines = flash_and_run(chip, port, directory)
    failures = 0 if variant == "float" else check_output(lines, variant)
    figures = {case: {"cycles, mean": r["mean"], **memory(r)} for case, r in recordings(lines).items()}
    for case, r in recordings(lines).items():
        # the worst frame depends on interrupts and flash cache misses: not judged
        print(f"{case:18s} cycles: mean {r['mean']:8d}  worst {r['worst']:8d}")
    return failures + (judge(figures, f"{chip}-board", update) if variant == "default" else 0)


# ---- builds

def build(chip, variant):
    directory = os.path.join(BUILD, chip, variant)
    config = os.path.join(directory, "sdkconfig")
    defaults = [os.path.join(APP, "sdkconfig.defaults")]
    if variant != "default":
        defaults.append(os.path.join(APP, "sdkconfig." + variant))
    if os.path.exists(config):
        os.remove(config)   # made anew, so that the files above always apply
    print(f"{chip}, {variant}: building")
    idf = ["idf.py", "-C", APP, "-B", directory, "-D", "SDKCONFIG=" + config, "-D", "SDKCONFIG_DEFAULTS=" + ";".join(defaults)]
    for step in (["set-target", chip], ["build"]):
        r = subprocess.run(idf + step, env={**os.environ, "LC3_WERROR": "1", "IDF_CCACHE_ENABLE": "1"},
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if r.returncode:
            sys.exit(r.stdout[-8000:])
    return directory


def check_placement(chip, variant, directory):
    toolchain, ram, _ = CHIPS[chip]
    symbols = {}    # a name can have several addresses
    nm = subprocess.run([toolchain + "-nm", os.path.join(directory, "bench.elf")], stdout=subprocess.PIPE, text=True, check=True)
    for line in nm.stdout.splitlines():
        address, _, name = line.rpartition(" ")
        symbols.setdefault(name, []).append(address[:8])

    failures = checked = 0
    for parts, where, prefixes in zip(VARIANTS[variant], ("internal RAM", "flash"), (ram, (FLASH,))):
        for part in parts:
            for name in CODE[part] + (VECTOR_CODE[part] if toolchain == XTENSA else []):
                checked += 1
                if not any(a.startswith(prefixes) for a in symbols.get(name, [])):
                    print(f"{name} is not in {where}: {symbols.get(name, 'not found')}  FAIL")
                    failures += 1
    print(f"{chip}, {variant}: {checked - failures} of {checked} functions are in internal RAM or flash as the options say")
    return failures


def library_sizes(path):
    """code in internal RAM, static RAM and flash (with what is copied from there to RAM) of the codec library"""
    def report(fmt):
        return subprocess.run([sys.executable, "-m", "esp_idf_size", "--archives", "--format", fmt, path],
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    r = report("json2")     # ESP-IDF 6; the tool of ESP-IDF 5 has "json" only
    if r.returncode:
        lib = json.loads(report("json").stdout)["liblc3.a"]
        iram = lib.get(".iram0.text", 0)
        return {"iram": iram, "ram": lib["ram_st_total"] - iram, "flash": lib["flash_total"]}

    lib = next(a for a in json.loads(r.stdout).values() if a["abbrev_name"] == "liblc3.a")
    s = {}      # a section can be in several memory types: on the ESP32-S3, .iram0.text is in IRAM and in DIRAM
    for m in lib["memory_types"].values():
        for name, v in m["sections"].items():
            s[name] = s.get(name, 0) + v["size"]
    iram = s.get(".iram0.text", 0)
    ram = sum(v for name, v in s.items() if name.startswith(".dram0."))
    flash = sum(v for name, v in s.items() if name.startswith(".flash."))
    return {"iram": iram, "ram": ram, "flash": flash + iram + s.get(".dram0.data", 0)}


# ---- runs

def flash_and_run(chip, port, directory):
    import serial
    subprocess.run([sys.executable, "-m", "esptool", "--chip", chip, "-p", port, "-b", "460800", "write_flash",
                    "@flash_args"], cwd=directory, check=True, stdout=subprocess.DEVNULL)
    time.sleep(1)
    with serial.Serial(port, 115200, timeout=1) as s:
        return read_run(s.readline)


def emulate(chip, directory):
    """instructions per cycle of the emulated counter, and the lines of a run"""
    with tempfile.TemporaryDirectory() as tmp:
        flash, out = os.path.join(tmp, "flash.bin"), os.path.join(tmp, "out.txt")
        subprocess.run([sys.executable, "-m", "esptool", "--chip", chip, "merge_bin", "--fill-flash-size", "4MB", "-o",
                        flash, "@flash_args"], cwd=directory, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        open(out, "w").close()
        # -icount: time is the count of instructions, so that a run always gives the same figures
        qemu = subprocess.Popen([CHIPS[chip][2], "-M", chip, "-icount", "shift=2", "-display", "none", "-monitor", "none",
                                 "-serial", "file:" + out, "-drive", f"file={flash},if=mtd,format=raw"],
                                stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            with open(out, "rb") as f:
                lines = read_run(lambda: f.readline() or (qemu.poll() is None and time.sleep(0.2)) or b"")
        finally:
            qemu.kill()
    cycles, instructions = map(int, re.search(r"(\d+) cycles for (\d+) instructions", lines[0]).groups())
    # QEMU does not save the vector registers of a task: the test of that needs a board (main/clobber.h)
    return instructions / cycles, [line for line in lines if not line.startswith("CLOBBER")]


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
            lines = [line]
        elif "BENCH END" in line and lines:
            return lines
        elif lines:
            lines.append(line)
    sys.exit("no complete run received")


def recordings(lines):
    """the figures of each recording, of its last round"""
    found = {}
    for line in lines:
        m = re.search(r"BENCH (\S+) round \d+ .* mean (\d+) worst (\d+) .* stack (\d+) peak (\d+) stable (\d+)", line)
        if m:
            found[m[1]] = dict(zip(("mean", "worst", "stack", "peak", "stable"), map(int, m.groups()[1:])))
    return found


def memory(r):
    return {"stack": r["stack"], "heap, peak": r["peak"], "heap, stable": r["stable"]}


# ---- verdicts

def check_output(lines, variant):
    with tempfile.TemporaryDirectory() as tmp:
        src = os.path.join(ROOT, "liblc3/src")
        subprocess.run(["gcc", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-DLC3_PLUS=0", "-DLC3_PLUS_HR=0",
                        "-DLC3_REFERENCE_PATHS=0", f"-DLC3_ENCODER_LTPF={int(variant != 'noltpf')}",
                        "-I" + os.path.join(ROOT, "liblc3/include"), "-I" + src, "-o", tmp + "/h",
                        os.path.join(APP, "host_hashes.c"), os.path.join(APP, "main/synth.c")]
                       + [os.path.join(src, f) for f in sorted(os.listdir(src)) if f.endswith(".c")] + ["-lm"], check=True)
        host = subprocess.run([tmp + "/h", os.path.join(ROOT, "test/bench_data")], check=True, stdout=subprocess.PIPE, text=True)
    want = dict(line.split() for line in host.stdout.splitlines())
    if variant in ("encoder", "decoder"):
        want = {name: h for name, h in want.items() if name.startswith(variant[:3])}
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
        if line.startswith("CLOBBER"):
            m = re.search(r"interruptions (\d+) damaged (\d+)", line)
            bad = not m or m[1] == "0" or m[2] != "0"
            print(line + ("  FAIL" if bad else ""))
            failures += bad
    if not failures:
        print(f"the output of {len(want)} cases is that of the C code on this machine")
    return failures


def judge(figures, name, update):
    path = os.path.join(APP, "baseline", name + ".json")
    if update:
        with open(path, "w") as f:
            f.write("{\n" + ",\n".join(f" {json.dumps(k)}: {json.dumps(v)}" for k, v in figures.items()) + "\n}\n")
        print(f"{path} updated")
        return 0
    with open(path) as f:
        base = json.load(f)
    failures = 0
    print(f"against {os.path.relpath(path, ROOT)}:")
    print(f"{'':26s} {'figure':20s} {'baseline':>9s} {'now':>9s} {'change':>8s} {'limit':>6s}")
    for case in list(base) + [c for c in figures if c not in base]:
        b, n = base.get(case, {}), figures.get(case, {})
        for key in list(b) + [k for k in n if k not in b]:
            if key not in b or key not in n:
                print(f"{case:26s} {key:20s} only in the {'baseline' if key in b else 'results'}  FAIL")
                failures += 1
                continue
            limit = LIMITS.get(key, 2.0)
            bad = n[key] * 100 > b[key] * (100 + limit)
            change = 100 * (n[key] / b[key] - 1) if b[key] else 0.0
            failures += bad
            print(f"{case:26s} {key:20s} {b[key]:9d} {n[key]:9d} {change:+7.2f}% {limit:5.0f}%{'  FAIL' if bad else ''}")
    return failures


if __name__ == "__main__":
    sys.exit(main())
