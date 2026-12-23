#!/usr/bin/env python3
"""Runs the LC3 conformance test software on this tree, inside the image of docker/Dockerfile; started by run.sh.

/repo is the tree, /software.zip the user's copy of the test software, /work the work directory. The script of the test
software runs unmodified, one process per test, each in its own directory. The settings of a test are those of its .cfg
file in the package, with the commands of the codec under test and of PEAQ filled in, as the readme of the package asks.
"""
import argparse
import concurrent.futures
import glob
import hashlib
import os
import re
import shutil
import subprocess
import sys
import time
import zipfile

WORK = "/work"
SCRIPT = "conformanceCheck.py"
COMMANDS = {
    "encoder": WORK + '/bin/elc3 -b {bitrate} -m {frame_ms} {options} "{input}" "{output}"',
    "decoder": WORK + '/bin/dlc3 {options} "{input}" "{output}"',
    "peaq_bin": '/repo/test/conformance/peaq_retry.sh --advanced "{reference}" "{test}"',
    "peaq_odg_regex": r"Objective Difference Grade:\s+(-?\d+\.\d+)",
}
MODES = {"ENC": "encode", "DEC": "decode", "EDC": "encdec"}
TIMEOUT_S = 3600
WINE = os.environ["HOME"] + "/wine"   # wine wants a parent directory that the user owns


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--jobs", type=int, default=0)
    ap.add_argument("--cflags", default="")
    ap.add_argument("patterns", nargs="*")
    args = ap.parse_args()
    jobs = args.jobs or max(1, (os.cpu_count() or 2) // 2)

    build_codec(args.cflags.split())
    package = unpack()
    tests, skipped = select(package, args.patterns)
    if not tests:
        sys.exit("no test selected")
    subprocess.run(["wineboot", "-i"], env=wine_env(WINE), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.run(["wineserver", "-w"], env=wine_env(WINE))
    prepare_items(package, tests[0])

    run_dir = os.path.join(WORK, "runs", time.strftime("%Y-%m-%d_%H-%M-%S"))
    os.makedirs(run_dir)
    print(f"{len(tests)} tests, {jobs} in parallel; {skipped} at 44.1 kHz left out (elc3 and dlc3 do not take that rate)",
          flush=True)
    hangs = os.environ["PEAQ_HANG_LOG"] = run_dir + "/peaq_hangs.log"
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        results = list(pool.map(lambda t: run_test(package, run_dir, t), tests))
    if os.path.exists(hangs):
        with open(hangs) as f:
            print(f"peaq hung and was killed {len(f.readlines())} times, see {hangs}")
    return report(results, run_dir)


def build_codec(cflags):
    os.makedirs(WORK + "/bin", exist_ok=True)
    lc3 = "/repo/liblc3"
    for tool in ("elc3", "dlc3"):
        subprocess.run(["gcc", "-O2", "-std=gnu17", "-w", "-DLC3_PLUS=0", "-DLC3_PLUS_HR=0", "-DLC3_REFERENCE_PATHS=0",
                        *cflags, "-I/repo/include", f"-I{lc3}/include", f"-I{lc3}/src", *sorted(glob.glob(lc3 + "/src/*.c")),
                        *(f"{lc3}/tools/{f}.c" for f in (tool, "lc3bin", "wave")), "-lm", "-o", f"{WORK}/bin/{tool}"],
                       check=True)


def unpack():
    """the directory of the script of the package, unpacked once per zip file"""
    with open("/software.zip", "rb") as f:
        digest = hashlib.sha256(f.read()).hexdigest()
    top = os.path.join(WORK, "software-" + digest[:16])
    if not os.path.isdir(top):
        shutil.rmtree(top + ".tmp", ignore_errors=True)
        try:
            with zipfile.ZipFile("/software.zip") as z:
                z.extractall(top + ".tmp")
        except zipfile.BadZipFile:
            sys.exit("the file is not a zip file")
        os.rename(top + ".tmp", top)
    found = glob.glob(f"{top}/**/{SCRIPT}", recursive=True)
    if len(found) != 1:
        sys.exit(f"the zip file is not the LC3 conformance test software: {len(found)} files named {SCRIPT}")
    package = os.path.dirname(found[0])
    reference = package + "/LC3_bin_current"   # where the readme wants the reference program
    if not os.path.isdir(reference):
        os.makedirs(reference)
        shutil.copy(package + "/LC3.exe", reference)
    return package


def select(package, patterns):
    """the tests, as (name, frame duration, sampling rate, bitrate, text of the .cfg file), and the count left out"""
    tests, skipped = [], 0
    for path in sorted(glob.glob(package + "/*/LC3.*.cfg")):
        name = os.path.basename(path)[:-4]
        if patterns and not any(p in name for p in patterns):
            continue
        with open(path) as f:
            text = f.read()
        _, rate, bitrate = re.search(r"^configs\s*=\s*(\w+),\s*(\d+),\s*(\d+)", text, re.M).groups()
        frame_ms = re.search(r"^frame_ms\s*=\s*([\d.]+)", text, re.M)[1]
        if rate == "44100":
            skipped += 1
        else:
            tests.append((name, frame_ms, int(rate), int(bitrate), text))
    return tests, skipped


def settings(test):
    """the .cfg file with our commands. Some EDC files of the package have the name and the mode of the DEC test inside:
    the name of the file decides"""
    name, text = test[0], test[4]
    inner = re.search(r"^enabled_tests\s*=\s*(\S+)", text, re.M)[1]
    text = re.sub(rf"^(enabled_tests\s*=\s*|\[){re.escape(inner)}", rf"\g<1>{name}", text, flags=re.M)
    for key, value in COMMANDS.items():
        text, n = re.subn(rf"^{key}\s*=.*$", lambda _: f"{key} = {value}", text, flags=re.M)
        if n != 1:
            sys.exit(f"{name}: {n} settings named {key}")
    return re.sub(r"^(configs\s*=\s*)\w+", rf"\g<1>{MODES[name.split('.')[1]]}", text, flags=re.M)


def wine_env(prefix):
    os.makedirs(os.environ["HOME"], exist_ok=True)
    return dict(os.environ, WINEPREFIX=prefix)


def prepare_items(package, test):
    """one run in the package's directory: the script downloads SoX and the test items (EBU SQAM) and converts them"""
    done = package + "/.items_ready"
    if os.path.exists(done):
        return
    print("downloading and preparing the test items", flush=True)
    result = execute(package, test, WINE)
    if result is None:
        sys.exit(f"the first run did not complete, see {package}/out.log")
    open(done, "w").close()


def run_test(package, run_dir, test):
    """(test, passed or None, seconds, report file); a run that does not complete (wine) is repeated once"""
    start = time.time()
    for attempt in (1, 2):
        d = os.path.join(run_dir, test[0] + ("" if attempt == 1 else "_again"))
        os.makedirs(d + "/test_items")
        for name in os.listdir(package):
            if name != "test_items" and not name.endswith((".html", ".log", "run.cfg")) and not name.startswith("lc3_conf"):
                if name == "rms":
                    continue   # the script builds it
                os.symlink(os.path.join(package, name), os.path.join(d, name))
        for name in os.listdir(package + "/test_items"):
            if not name.endswith(".48k.wav"):   # written by every run
                os.symlink(f"{package}/test_items/{name}", f"{d}/test_items/{name}")
        prefix = f"{WINE}-{test[0]}-{attempt}"
        shutil.copytree(WINE, prefix, symlinks=True)
        passed = execute(d, test, prefix)
        shutil.rmtree(prefix, ignore_errors=True)
        if passed is not None:
            break
        print(f"{test[0]}: did not complete, see {d}/out.log", flush=True)
    html = glob.glob(d + f"/{test[0]}_*.html")
    return test, passed, time.time() - start, html[0] if html else None


def execute(directory, test, prefix):
    with open(directory + "/run.cfg", "w") as f:
        f.write(settings(test))
    with open(directory + "/out.log", "w") as log:
        try:
            subprocess.run([sys.executable, SCRIPT, "-w", "2", "run.cfg"], cwd=directory, env=wine_env(prefix),
                           stdout=log, stderr=subprocess.STDOUT, timeout=TIMEOUT_S)
        except subprocess.TimeoutExpired:
            pass
    with open(directory + "/out.log", errors="replace") as log:
        m = re.search(rf'Conformance test for "{re.escape(test[0])}".* (passed|failed)!', log.read())
    return m and m[1] == "passed"


def largest(html):
    """the item with the largest ODG difference, or for a decoder test the largest RMS difference"""
    worst = None
    with open(html) as f:
        text = f.read()
    for row in re.findall(r"<tr><td>(.*?)</tr>", text, re.S):
        cells = [re.sub(r"^.*>", "", c) for c in row.split("</td>")]
        if len(cells) < 7 or cells[0] == "worst value":
            continue
        cell, unit = (cells[5], "dB RMS") if cells[0] == "decode" else (cells[5], "ODG")
        value = float(cell.split()[0])
        if worst is None or value > worst[0]:
            worst = (value, unit, cell.split("(")[1].rstrip(")"), cells[1])
    return f"{worst[0]:.3f} {worst[1]}, limit {float(worst[2]):.3f} ({worst[3]})" if worst else ""


def report(results, run_dir):
    print(f"\n{'test':22s} {'frame':>7s} {'rate':>9s} {'bit/s':>7s}  result  largest difference (item)")
    for (name, frame_ms, rate, bitrate, _), passed, _, html in results:
        print(f"{name:22s} {frame_ms + ' ms':>7s} {rate:6d} Hz {bitrate:7d}  "
              f"{'ERROR ' if passed is None else 'passed' if passed else 'FAILED'}  {largest(html) if html else ''}")
    good = sum(r[1] is True for r in results)
    print(f"\n{good} of {len(results)} tests passed; reports of the test software in WORK{run_dir[len(WORK):]}")
    print(f"CONFORMANCE TESTS: {'PASS' if good == len(results) else 'FAIL'}")
    return 0 if good == len(results) else 1


if __name__ == "__main__":
    sys.exit(main())
