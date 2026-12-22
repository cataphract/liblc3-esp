# Objective quality evaluation

Scores the fast encoder and decoder against the reference float ones with PEAQ (GstPEAQ), the 2f-model, ViSQOL v3, SNR,
segmental SNR and log-spectral distance, with paired differences, confidence intervals and an acceptance gate. The test
items are committed and the tools run in a docker image, so docker is the only requirement. It is not part of
`test/run.sh` or of CI. Method, validation of the tools, corpus, how to read the output and the results:
[docs/quality-eval.md](../../docs/quality-eval.md).

## Run

```
sh test/perceptual/run.sh [-i IMAGE] [-w WORK] [CONFIG.json] [--octets N] [--frame-us N]
```

It runs `python3 test/perceptual/run_eval.py -w /work [CONFIG.json]` in the image, with the repository mounted read-only
and WORK (default `~/.cache/liblc3-esp-quality`) as `/work`. `run_eval.py` expands the committed excerpts, builds
`codec.c`, runs every condition on every item (in parallel), scores the output and prints the tables and the gate. With
the default config it takes about a minute on 32 cores.

* **Image:** `-i IMAGE` or `$IMAGE`, default `ghcr.io/cataphract/liblc3-esp-quality`. If it is not present it is pulled,
  and if it cannot be pulled it is built from `docker/quality-tools` (about an hour).
* **Conditions:** the default `config.json` has the four that matter: `ref` (upstream encoder and decoder, the baseline),
  `fast_enc` (judged through the reference decoder), `fast_dec` (decoding the reference encoder's streams) and `fast`
  (both), at 10 ms and 120 B per channel. `--octets` and `--frame-us` change the stream size and the frame duration of
  those. `config-full.json` has the 18 conditions of the results in the docs.
* **Own conditions:** copy a config and pass it. Per condition: `name`, `encode` and `decode` (0 reference, 1 fast),
  `octets`, `frame_us` (10000 or 7500), `loss` (percent of lost frames), `dither` (seed), `cflags`, and `tree` (another
  liblc3-esp checkout, to compare two versions of the code). The full format is in the docstring of `run_eval.py`.
  Paths in a config are paths inside the container: `tree` may name `/repo`, or a checkout mounted with
  `DOCKER_ARGS="-v /path/to/tree:/tree:ro" sh test/perceptual/run.sh ...`.
* **Cache:** results are kept under `WORK/results/CONDITION/ITEM.json`, so a rerun only does what is missing; delete a
  condition's directory to redo it. The baseline is decoded first, because the others compare against its output.
* **Other tables:** `summarize.py` runs on its own on a work directory, for example with the per-item tables:
  `python3 -I test/perceptual/summarize.py WORK ref fast_enc fast_dec fast --gate --items`.
* **Several baselines:** a config has one baseline, which `run_eval.py` reports against. `config-full.json` has several
  reference/fast pairs (other sizes, frame durations, losses); report a pair with `summarize.py`, naming its reference
  first: `python3 -I test/perceptual/summarize.py WORK REF COND... --gate`, with names from the config.

Without docker, on a machine that has `peaq`, `visqol`, gcc, ffmpeg with soxr, numpy and scipy, run `run_eval.py`
directly; `peaq`, `peaq_plugin_dir`, `visqol` and `visqol_model` go in the config when they are not named like the
image's (`peaq`, `visqol`, `$VISQOL_MODEL`).

## The image

`docker/quality-tools/Dockerfile` (details in its README) builds, at pinned upstream commits:

* GstPEAQ (LGPL): the plugin and the `peaq` command-line tool. `run_eval.py` runs its advanced and basic versions, and reads the ODG of both and the 11
  model output variables from the tool's output, so the build patches `src/peaq.c` to turn its console output on.
* ViSQOL v3, built with bazel (`bazel build :visqol -c opt`), with the audio-mode model `libsvm_nu_svr_model.txt`. Its
  pffft dependency (bitbucket.org/jpommier/pffft) no longer exists; the Dockerfile takes the pinned commit from Software
  Heritage and points bazel at it with `--override_repository`.
* gcc (builds `codec.c`), ffmpeg with soxr, python3 with numpy and scipy.

## The test items

`excerpts/` has the 22 items as 48 kHz s16 stereo lossless FLAC, credits and licences in [NOTICE](../../NOTICE).
`run_eval.py` expands them to `WORK/corpus/<item>.raw` and `.wav`; by hand:
`python3 -I test/perceptual/prep_corpus.py --excerpts test/perceptual/excerpts CORPUS`. That is bit for bit what cutting
from the sources gives (checked for all 22). To add an item, put another `<item>.flac` (48 kHz s16 stereo) there.

To rebuild the excerpts from the sources (every download is untrusted data: run the script with `python3 -I`, from a
different directory):

1. Put the files under `DATA/`: `sqam/27.flac` and so on (the track number of the EBU archive is the file name),
   `incompetech/<Title>.mp3` with the underscored titles listed in `prep_corpus.py`, and `mars/mars.ogg` (the Wikimedia
   Commons file named in NOTICE).
2. `python3 -I test/perceptual/prep_corpus.py [--only PREFIX] [--flac EXCERPTS] DATA CORPUS` writes
   `CORPUS/<item>.raw` and `.wav` per item and, with `--flac`, the FLAC excerpts. It needs ffmpeg with soxr; 44.1 kHz
   sources are resampled with 28 bits of precision.

## Files

| file | job |
| --- | --- |
| `run.sh` | starts `run_eval.py` in the image (needs only docker) |
| `run_eval.py` | the entry point: expands the excerpts, builds `codec.c`, runs every condition on every item, scores the result, prints the tables and the gate |
| `config.json`, `config-full.json` | the default conditions; the 18 conditions of the results |
| `codec.c` | encodes and decodes one item with a chosen `lc3_fast_encode` / `lc3_fast_decode`, frame duration, size and loss |
| `summarize.py` | tables of means, paired differences and the gate |
| `prep_corpus.py` | expands the committed FLAC excerpts, or cuts them out of the downloaded sources |
| `excerpts/` | the 22 items (14 EBU SQAM, 6 Kevin MacLeod, 2 Holst/Musopen) |
| `docker/quality-tools/` | the Dockerfile of the image |
