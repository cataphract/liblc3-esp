"""Markdown tables from run_eval.py results.

    python3 -I summarize.py WORK BASE COND [COND ...] [--items] [--gate]

Prints, for BASE and every COND: the mean and worst item of each metric; then for every COND the paired difference
to BASE over the items (mean, 95 % t confidence interval, worst item, Wilcoxon signed-rank p). --items adds per-item
tables of ODG and MOS-LQO. --gate applies the acceptance gate (see GATE) to every COND against BASE;
the exit status is 1 when one of them fails it.
"""
import json
import math
import os
import sys

import numpy as np
from scipy import stats

# metric key, label, True if higher is better
METRICS = [("odg", "ODG", True), ("visqol", "MOS-LQO", True), ("odg_basic", "basic ODG", True), ("mms_2f", "2f MMS", True),
           ("snr", "SNR dB", True), ("segsnr", "segSNR dB", True), ("lsd", "LSD dB", False)]

# acceptance gate of a condition against the baseline
GATE = {
    "odg_mean": -0.05,      # mean delta ODG (PEAQ advanced) >= -0.05
    "odg_item": -0.07,      # no item worse than -0.07 ODG (the LC3 test suite's limit with GstPEAQ)
    "visqol_ci": True,      # MOS-LQO: the 95 % CI of the mean delta must include values >= -noise
    "snr_mean": -0.5,       # mean SNR loss <= 0.5 dB
    "segsnr_mean": -0.5,    # mean segSNR loss <= 0.5 dB
    "lsd_mean": 0.1,        # mean LSD rise <= 0.1 dB
}


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    flags = {a for a in sys.argv[1:] if a.startswith("--")}
    sys.exit(0 if summarize(args[0], args[1], args[2:], "--gate" in flags, "--items" in flags) else 1)


def summarize(work, base, conds, gate=False, items=False):
    """Prints the tables of the results in WORK of BASE and the conditions CONDS (see the module docstring)."""
    data = {c: load(work, c) for c in [base] + conds}
    names = sorted(data[base])

    print("| condition | " + " | ".join(f"{lab} mean | worst" for _, lab, _ in METRICS) + " |")
    print("|---|" + "---|---|" * len(METRICS))
    for c in [base] + conds:
        row = [c]
        for key, _, hib in METRICS:
            v = np.array([data[c][i][key] for i in names])
            w = int(np.argmin(v) if hib else np.argmax(v))
            row += [f"{v.mean():.3f}", f"{v[w]:.3f} ({short(names[w])})"]
        print("| " + " | ".join(row) + " |")
    print()

    print(f"Paired differences to `{base}` over {len(names)} items (positive = better for all but LSD):\n")
    print("| condition | metric | mean delta | 95 % CI | worst item delta | Wilcoxon p | identical items |")
    print("|---|---|---|---|---|---|---|")
    for c in conds:
        for key, lab, hib in METRICS:
            d = np.array([data[c][i][key] - data[base][i][key] for i in names])
            lo, hi = ci95(d)
            w = int(np.argmin(d) if hib else np.argmax(d))
            p = wilcoxon(d)
            same = int(np.sum(d == 0))
            print(f"| {c} | {lab} | {d.mean():+.4f} | [{lo:+.4f}, {hi:+.4f}] | {d[w]:+.4f} ({short(names[w])}) | "
                  f"{p} | {same} |")
    print()

    passed = True
    if gate:
        noise = float(os.environ.get("VISQOL_NOISE", "0.02"))
        print(f"Gate against `{base}` (MOS-LQO noise {noise}):\n")
        print("| condition | dODG mean | worst item dODG | dMOS-LQO CI high | dSNR | dsegSNR | dLSD | verdict |")
        print("|---|---|---|---|---|---|---|---|")
        for c in conds:
            dd = {k: np.array([data[c][i][k] - data[base][i][k] for i in names]) for k, _, _ in METRICS}
            ok = []
            ok.append(dd["odg"].mean() >= GATE["odg_mean"])
            ok.append(dd["odg"].min() >= GATE["odg_item"])
            ok.append(ci95(dd["visqol"])[1] >= -noise)
            ok.append(dd["snr"].mean() >= GATE["snr_mean"])
            ok.append(dd["segsnr"].mean() >= GATE["segsnr_mean"])
            ok.append(dd["lsd"].mean() <= GATE["lsd_mean"])
            passed = passed and all(ok)
            print(f"| {c} | {dd['odg'].mean():+.4f} | {dd['odg'].min():+.4f} | {ci95(dd['visqol'])[1]:+.4f} | "
                  f"{dd['snr'].mean():+.3f} | {dd['segsnr'].mean():+.3f} | {dd['lsd'].mean():+.4f} | "
                  f"{'PASS' if all(ok) else 'FAIL'} |")
        print()

    if items:
        for key, lab, _ in METRICS[:2] + METRICS[4:5]:
            print(f"Per item {lab}:\n")
            print("| item | " + " | ".join(c for c in [base] + conds) + " |")
            print("|---|" + "---|" * (1 + len(conds)))
            for i in names:
                print(f"| {i} | " + " | ".join(f"{data[c][i][key]:.3f}" for c in [base] + conds) + " |")
            print()

    return passed


def load(work, cond):
    d = os.path.join(work, "results", cond)
    return {f[:-5]: json.load(open(os.path.join(d, f))) for f in os.listdir(d) if f.endswith(".json")}


def ci95(d):
    if len(d) < 2 or np.all(d == d[0]):
        return float(d.mean()), float(d.mean())
    h = stats.t.ppf(0.975, len(d) - 1) * d.std(ddof=1) / math.sqrt(len(d))
    return float(d.mean() - h), float(d.mean() + h)


def wilcoxon(d):
    if np.all(d == 0):
        return "-"
    try:
        return f"{stats.wilcoxon(d).pvalue:.3g}"
    except ValueError:
        return "-"


def short(item):
    return item.split("_", 1)[1] if "_" in item else item


if __name__ == "__main__":
    main()
