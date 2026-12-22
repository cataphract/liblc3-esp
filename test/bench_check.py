#!/usr/bin/env python3
"""Compares benchmark figures with a committed baseline.

    python3 test/bench_check.py BASELINE.json RESULTS.json [--update]

Both files map a case to its figures. Exits with 1 if a figure is above the baseline by more than its limit (LIMITS,
in percent), or if a case or figure is in only one of the files. A changed output hash is only reported. --update
replaces the baseline by the results instead.
"""
import json
import shutil
import sys

LIMITS = {"flash": 5.0}   # every other figure: CPU time, RAM or code in internal RAM
DEFAULT_LIMIT = 2.0


def main():
    args = [a for a in sys.argv[1:] if a != "--update"]
    if "--update" in sys.argv[1:]:
        shutil.copyfile(args[1], args[0])
        print(f"{args[0]} updated")
        return 0
    with open(args[0]) as b, open(args[1]) as r:
        return check(json.load(b), json.load(r))


def check(base, new):
    failures = 0
    print(f"{'case':24s} {'figure':20s} {'baseline':>9s} {'now':>9s} {'change':>8s} {'limit':>6s}")
    for case in sorted(base.keys() | new.keys()):
        b, n = base.get(case, {}), new.get(case, {})
        for key in sorted(b.keys() | n.keys()):
            if key not in b or key not in n:
                print(f"{case:24s} {key:20s} only in the {'baseline' if key in b else 'results'}  FAIL")
                failures += 1
            elif key == "hash":
                if b[key] != n[key]:
                    print(f"{case:24s} note: the output differs from the baseline's")
            else:
                limit = LIMITS.get(key, DEFAULT_LIMIT)
                bad = n[key] * 100 > b[key] * (100 + limit)
                change = 100 * (n[key] / b[key] - 1) if b[key] else 0.0
                failures += bad
                print(f"{case:24s} {key:20s} {b[key]:9d} {n[key]:9d} {change:+7.2f}% {limit:5.0f}%{'  FAIL' if bad else ''}")
    print(f"BENCHMARK GATE: {'FAIL (%d)' % failures if failures else 'PASS'}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
