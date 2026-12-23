"""Evaluates the fast encoder and decoder against the reference ones: expands the committed excerpts, encodes and
decodes every item under every condition, scores the decoded output, prints the tables and the gate.

    python3 run_eval.py [-w WORK] [--octets N] [--frame-us N] [CONFIG.json]

Without CONFIG.json the conditions of config.json (next to this script) run. --octets and --frame-us run only the
conditions judged against the main "baseline", with that stream size and frame duration. WORK (default ./work) holds builds, decoded audio and results; results already on
disk are kept, so a rerun only does what is missing (delete WORK/results/COND to redo a condition). Without "corpus" in
the config the committed excerpts are expanded into WORK/corpus. The tools are found as "peaq", "visqol" and
$VISQOL_MODEL (and $GST_PLUGIN_PATH_1_0 for the plugin) unless the config says otherwise, which is how the docker image
of test/perceptual/docker/quality-tools has them (test/perceptual/run.sh runs this script in it).

CONFIG.json:
  {"work": dir for builds, decoded audio and results (default: -w),
   "corpus": dir of prep_corpus.py output (default: WORK/corpus, the expanded excerpts),
   "peaq": GstPEAQ "peaq" binary, "peaq_plugin_dir": dir of libgstpeaq.so (optional),
   "visqol": ViSQOL binary, "visqol_model": its libsvm model file (audio mode),
   "baseline": condition name the paired comparisons and "vs baseline" SNR are taken against, unless a condition
               names its own,
   "conditions": [{"name": ..., "tree": liblc3-esp checkout (default: the checkout holding this script),
                   "encode": lc3_fast_encode, 0 or 1 (default 1), "decode": lc3_fast_decode, 0 or 1 (default 1),
                   "octets": 120, "frame_us": 10000, "dither": 0, "loss": 0,
                   "rate": 48000, "baseline": name of a condition (default: the main one),
                   "cflags": ["-DNAME=VALUE", ...]}, ...]}

The reference paths (encode or decode 0) are always compiled in (-DLC3_REFERENCE_PATHS=1). Every condition encodes
both channels of the item with two mono encoders and decodes with the decoder of its own setting (codec.c); "loss" is
the percentage of lost frames (concealed by the decoder). "rate" is the sampling rate of the codec: below 48000 the
item is resampled to it, and the output back to 48 kHz; the output is then compared with the item after the same two
conversions, so that the scores judge the codec and not the lost bandwidth. Typical conditions: the reference (encode 0, decode 0),
the fast encoder judged through the reference decoder (encode 1, decode 0), the fast decoder on the reference
encoder's streams (encode 0, decode 1) and both fast (encode 1, decode 1).

Per item and condition it writes WORK/results/COND/ITEM.json with: SNR, segSNR, LSD (the definitions of
test/quality.c, per channel, averaged over L and R), SNR against the baseline's decoded output, the ODG of
PEAQ advanced ("odg") and the ViSQOL v3 audio-mode MOS-LQO.
"""
import concurrent.futures
import json
import os
import re
import subprocess
import sys
import wave

import numpy as np

import prep_corpus
import summarize

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_TREE = os.path.abspath(os.path.join(HERE, "..", ".."))


def main():
    args = sys.argv[1:]
    work, octets, frame_us, cfg_path = "work", None, None, os.path.join(HERE, "config.json")
    while args:
        if args[0] == "-w":
            work = args[1]
        elif args[0] == "--octets":
            octets = int(args[1])
        elif args[0] == "--frame-us":
            frame_us = int(args[1])
        else:
            cfg_path = args[0]
            args = args[1:]
            continue
        args = args[2:]
    cfg = json.load(open(cfg_path))
    if octets or frame_us:
        cfg["conditions"] = [c for c in cfg["conditions"] if c.get("baseline", cfg["baseline"]) == cfg["baseline"]]
    for c in cfg["conditions"]:
        c.setdefault("baseline", cfg["baseline"])
        if octets:
            c["octets"] = octets
        if frame_us:
            c["frame_us"] = frame_us
    cfg.setdefault("work", work)
    cfg.setdefault("peaq", "peaq")
    cfg.setdefault("peaq_plugin_dir", os.environ.get("GST_PLUGIN_PATH_1_0", ""))
    cfg.setdefault("visqol", "visqol")
    cfg.setdefault("visqol_model", os.environ.get("VISQOL_MODEL", ""))
    if "corpus" not in cfg:
        cfg["corpus"] = os.path.join(cfg["work"], "corpus")
        excerpts = os.path.join(HERE, "excerpts")
        if len(os.listdir(excerpts)) != len([f for f in os.listdir(cfg["corpus"]) if f.endswith(".raw")]
                                              if os.path.isdir(cfg["corpus"]) else []):
            prep_corpus.expand(excerpts, cfg["corpus"])
    run(cfg)
    passed = True
    for base in dict.fromkeys(c["baseline"] for c in cfg["conditions"]):
        conds = [c["name"] for c in cfg["conditions"] if c["baseline"] == base and c["name"] != base]
        if conds:
            passed = summarize.summarize(cfg["work"], base, conds, gate=True) and passed
    print(f"PERCEPTUAL GATE: {'PASS' if passed else 'FAIL'}")
    sys.exit(0 if passed else 1)


def run(cfg):
    work = cfg["work"]
    items = sorted(f[:-4] for f in os.listdir(cfg["corpus"]) if f.endswith(".raw"))
    for c in cfg["conditions"]:
        c.setdefault("tree", DEFAULT_TREE)
    builds = {(c["tree"], tuple(c.get("cflags", []))) for c in cfg["conditions"]}
    binaries = {b: build_codec(b[0], b[1], work) for b in sorted(builds)}

    jobs = []
    for cond in cfg["conditions"]:
        for item in items:
            jobs.append((cfg, cond, item, binaries[(cond["tree"], tuple(cond.get("cflags", [])))]))
    # decode the baseline first: the other conditions compare against its output
    base = [j for j in jobs if j[1]["name"] == j[1]["baseline"]]
    rest = [j for j in jobs if j[1]["name"] != j[1]["baseline"]]
    print(f"{len(jobs)} jobs ({len(cfg['conditions'])} conditions x {len(items)} items); done ones are kept", file=sys.stderr)
    with concurrent.futures.ProcessPoolExecutor(max_workers=os.cpu_count()) as pool:
        rates = {c.get("rate", 48000) for c in cfg["conditions"]} - {48000}
        list(pool.map(resample_item, [(cfg, item, rate) for rate in sorted(rates) for item in items]))
        for batch in (base, rest):
            list(pool.map(run_job, batch))


def resample_item(job):
    """WORK/corpus_RATE: the item at RATE (.in.raw), and that back at 48 kHz (.raw, .wav), the reference of the scores"""
    cfg, item, rate = job
    d = os.path.join(cfg["work"], f"corpus_{rate}")
    os.makedirs(d, exist_ok=True)
    path = os.path.join(d, item)
    if not os.path.exists(path + ".wav"):
        resample(os.path.join(cfg["corpus"], item + ".raw"), 48000, path + ".in.raw", rate)
        resample(path + ".in.raw", rate, path + ".raw", 48000)
        write_wav(path + ".wav", read_raw(path + ".raw"))


def resample(src, src_rate, dst, dst_rate):
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", str(src_rate), "-ac", "2", "-i", src,
                    # soxr itself dithers 16-bit output, differently in each run: round its 32-bit output instead
                    "-af", f"aresample={dst_rate}:resampler=soxr:precision=28:osf=s32,aresample=osf=s16",
                    "-f", "s16le", dst], check=True)


def build_codec(tree, cflags, work):
    tag = re.sub(r"[^A-Za-z0-9]+", "_", os.path.abspath(tree) + "_" + "_".join(cflags)).strip("_")[-90:]
    out = os.path.join(work, "bin", tag)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    src = os.path.join(tree, "liblc3", "src")
    files = sorted(os.path.join(src, f) for f in os.listdir(src) if f.endswith(".c"))
    defs = ["-DLC3_PLUS=0", "-DLC3_PLUS_HR=0", "-DLC3_REFERENCE_PATHS=1"]
    subprocess.run(["gcc", "-O2", "-w"] + defs + list(cflags) + [
                    "-I" + os.path.join(tree, "liblc3", "include"), "-I" + src,
                    os.path.join(HERE, "codec.c")] + files + ["-lm", "-o", out], check=True)
    return out


def run_job(job):
    cfg, cond, item, codec = job
    work = cfg["work"]
    res_path = os.path.join(work, "results", cond["name"], item + ".json")
    if os.path.exists(res_path) and json.load(open(res_path)).get("peaq") == "advanced":
        return cond["name"] + "/" + item + " (cached)"
    dec_dir = os.path.join(work, "decoded", cond["name"])
    os.makedirs(dec_dir, exist_ok=True)
    os.makedirs(os.path.dirname(res_path), exist_ok=True)

    rate = cond.get("rate", 48000)
    corpus = cfg["corpus"] if rate == 48000 else os.path.join(work, f"corpus_{rate}")
    ref_raw = os.path.join(corpus, item + ".raw")
    ref_wav = os.path.join(corpus, item + ".wav")
    out_raw = os.path.join(dec_dir, item + ".raw")
    out_wav = os.path.join(dec_dir, item + ".wav")
    codec_in = ref_raw if rate == 48000 else os.path.join(corpus, item + ".in.raw")
    codec_out = out_raw if rate == 48000 else os.path.join(dec_dir, item + ".out.raw")
    subprocess.run([codec, str(cond.get("encode", 1)), str(cond.get("decode", 1)), str(cond["octets"]), codec_in,
                    codec_out, str(cond.get("dither", 0)), str(cond.get("loss", 0)), str(cond.get("frame_us", 10000)),
                    str(rate)], check=True)
    if rate != 48000:
        resample(codec_out, rate, out_raw, 48000)
    ref = read_raw(ref_raw)
    dec = read_raw(out_raw)
    if len(dec) != len(ref):
        raise ValueError(f"{cond['name']}/{item}: {len(dec)} samples instead of {len(ref)}")
    write_wav(out_wav, dec)

    r = {"item": item, "condition": cond["name"]}
    r.update(pcm_metrics(ref, dec))
    base_raw = os.path.join(work, "decoded", cond["baseline"], item + ".raw")
    if cond["name"] != cond["baseline"] and os.path.exists(base_raw):
        r["snr_vs_baseline"] = float(np.mean([snr(read_raw(base_raw)[:, c], dec[:, c]) for c in (0, 1)]))
    r.update(peaq(cfg, ref_wav, out_wav))
    r["visqol"] = visqol(cfg, ref_wav, out_wav)
    json.dump(r, open(res_path, "w"), indent=1)
    return cond["name"] + "/" + item


def read_raw(path):
    return np.fromfile(path, dtype="<i2").reshape(-1, 2).astype(np.float64)


def write_wav(path, x):
    with wave.open(path, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(48000)
        w.writeframes(np.clip(x, -32768, 32767).astype("<i2").tobytes())


# ---- SNR, segmental SNR and log-spectral distance as test/quality.c defines them ----
SKIP_HEAD, SKIP_TAIL = 20000, 3000


def pcm_metrics(ref, dec):
    out = {"snr": [], "segsnr": [], "lsd": []}
    for c in (0, 1):
        a, b = ref[:, c], dec[:, c]
        out["snr"].append(snr(a, b))
        out["segsnr"].append(segsnr(a, b))
        out["lsd"].append(lsd(a, b))
    return {k: float(np.mean(v)) for k, v in out.items()}


def snr(a, b):
    a, b = a[SKIP_HEAD:-SKIP_TAIL], b[SKIP_HEAD:-SKIP_TAIL]
    return 10 * np.log10(np.sum(a * a) / (np.sum((a - b) ** 2) + 1e-9))


def segsnr(a, b, fs=48000):
    seg = fs // 50
    acc, cnt = 0.0, 0
    s = SKIP_HEAD
    while s + seg < len(a) - SKIP_TAIL:
        x, y = a[s:s + seg], b[s:s + seg]
        sp = np.sum(x * x)
        if sp >= 1e4 * seg * 0.01:
            v = 10 * np.log10(sp / (np.sum((x - y) ** 2) + 1e-9))
            acc += min(35.0, max(-10.0, v))
            cnt += 1
        s += seg
    return acc / cnt if cnt else 0.0


def lsd(a, b):
    n, nb = 256, 20
    win = 0.5 - 0.5 * np.cos(2 * np.pi * np.arange(n) / n)
    band = np.arange(1, n // 2) * nb // (n // 2)
    acc, cnt = 0.0, 0
    s = SKIP_HEAD
    while s + n < len(a) - SKIP_TAIL:
        fa = np.abs(np.fft.rfft(win * a[s:s + n])[1:n // 2]) ** 2
        fb = np.abs(np.fft.rfft(win * b[s:s + n])[1:n // 2]) ** 2
        ea = np.bincount(band, fa, nb)
        eb = np.bincount(band, fb, nb)
        keep = ea >= 1e8
        d = 10 * np.log10((eb[keep] + 1) / ea[keep])
        acc += np.sum(d * d)
        cnt += int(np.sum(keep))
        s += n * 3
    return float(np.sqrt(acc / cnt)) if cnt else 0.0


# ---- perceptual models ----
def peaq(cfg, ref_wav, test_wav):
    """the ODG of PEAQ advanced"""
    env = dict(os.environ)
    if cfg.get("peaq_plugin_dir"):
        env["GST_PLUGIN_PATH"] = cfg["peaq_plugin_dir"]
    p = subprocess.run([cfg["peaq"], "--advanced", ref_wav, test_wav], capture_output=True, text=True, env=env, check=True)
    m = re.search(r"Objective Difference Grade: (-?[0-9.]+)", p.stdout)
    if not m:
        raise ValueError(f"no ODG for {test_wav}: {p.stdout}")
    return {"odg": float(m.group(1)), "peaq": "advanced"}


def visqol(cfg, ref_wav, test_wav):
    p = subprocess.run([cfg["visqol"], "--reference_file", ref_wav, "--degraded_file", test_wav,
                        "--similarity_to_quality_model", cfg["visqol_model"]],
                       capture_output=True, text=True, check=True)
    return float(re.search(r"MOS-LQO:\s+([0-9.]+)", p.stdout).group(1))


if __name__ == "__main__":
    main()
