# Objective quality evaluation

`test/perceptual/` holds host-side scripts that compare the fast encoder (`lc3_fast_encode` 1) and the fast decoder
(`lc3_fast_decode` 1) with the reference float paths (setting 0, bit-exact with upstream liblc3) using perceptual
models instead of listening. They run by hand, not as part of `sh test/run.sh` or CI; `test/run.sh` stays the fast gate
(accuracy, SNR-type limits, bit-exactness of setting 0); this evaluation answers "does it sound the same" on real music
and speech. How to run it, the tools and the corpus files: [test/perceptual/README.md](../test/perceptual/README.md).
This document has the method, the validation of the tools, the corpus, how to read the output and the results.

Labels used below: FACT = measured or read from the code, GUESS = inference.

## 1. Method

### Conditions

`test/perceptual/codec.c` takes a 48 kHz stereo s16 file and runs it through two mono LC3 encoders (left, right),
called one after the other in every frame interval (they share the fast encoder's scratch, so they never run
concurrently), and through two decoders. Per condition it sets `lc3_fast_encode` and `lc3_fast_decode`, the bytes per
channel and frame, the frame duration (10 or 7.5 ms), an optional percentage of lost frames (concealed by the decoder;
the same frames for every condition) and an optional input dither. The codec delay (`lc3_delay_samples`) is removed so
that output and original are sample aligned; the alignment was checked by cross-correlation (peak at lag 0, FACT). The
reference paths are always compiled in (`-DLC3_REFERENCE_PATHS=1`), as in `test/run.sh`.

The four useful conditions:

| condition | `encode` | `decode` | judges |
| --- | --- | --- | --- |
| reference | 0 | 0 | the baseline: upstream encoder and decoder |
| fast encoder | 1 | 0 | the encoder alone (its streams are decoded by the reference decoder) |
| fast decoder | 0 | 1 | the decoder alone (it decodes the reference encoder's streams) |
| both fast | 1 | 1 | what a product runs |

### Metrics

* PEAQ advanced version (ITU-R BS.1387), ODG, from GstPEAQ: the model the LC3 test suite judges encoders with, and the
  one the gate uses.
* PEAQ basic version, ODG and its 11 model output variables. Reported, not gated: it does not hear the pre-echo of an
  encoder without TNS (castanets at 10 ms, 120 B: +0.10 ODG against the reference in basic, -0.48 in advanced).
* The 2f-model (Kastner and Herre, 2019): MMS = 56.1345 / (1 + (-0.0282 AvgModDiff1 - 0.8628)^2) - 27.1451 ADB +
  86.3515 from the variables of PEAQ basic. It is reported but not gated; it exceeds 100 close to transparency (ADB < 0).
* ViSQOL v3 in audio mode (default SVR model), MOS-LQO.
* SNR, segmental SNR (20 ms segments, clamped to -10..35 dB) and 20-band log-spectral distance, with the definitions of
  `test/quality.c`, skipping the first 20000 and last 3000 samples, per channel, averaged over left and right; plus
  the SNR of the output against the baseline condition's output (how different the waveform is, not how good).
* Statistics (`summarize.py`): per item paired differences to the baseline; mean, 95 % t confidence interval, worst
  item, Wilcoxon signed-rank p, number of items with identical scores.

### Acceptance gate

`summarize.py --gate` judges every condition against the baseline. All of these must hold:

| quantity (paired over the items) | limit |
| --- | --- |
| mean dODG | >= -0.05 |
| worst single item dODG | >= -0.07, the limit of the LC3 test suite with GstPEAQ (which also fails an item that scores better) |
| dMOS-LQO | upper end of the 95 % CI of the mean >= -0.02 (the noise of the tool, `VISQOL_NOISE`) |
| mean dSNR, mean dsegSNR | >= -0.5 dB |
| mean dLSD | <= +0.1 dB |

In addition `sh test/run.sh` must pass. A condition whose decoded output is identical to the baseline's on every item
passes without the perceptual step. For a condition with lost frames, the baseline is the reference with the same
losses (add a reference condition with the same `loss`), not the loss-free one.

## 2. Validation of the tools

* ViSQOL reproduces its own conformance value: guitar48_stereo against its 64 kbps AAC version gives 4.34972 against
  the 4.349722 in its test suite (FACT).
* Ranking: the reference encoder at falling bytes per frame (10 ms, 48 kHz, 22 items) must be ordered the same way by
  every model. It is (FACT):

| reference at | ODG mean | ODG worst | basic ODG mean | basic ODG worst | MOS-LQO mean | MOS-LQO worst | 2f MMS | SNR dB | segSNR dB | LSD dB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 120 B (96 kbit/s) | -0.181 | -0.361 | -0.222 | -0.718 | 4.674 | 4.566 | 106.4 | 31.56 | 31.43 | 0.729 |
| 100 B (80 kbit/s) | -0.411 | -0.746 | -0.484 | -1.161 | 4.632 | 4.381 | 86.7 | 24.96 | 27.09 | 0.969 |
| 80 B (64 kbit/s) | -0.800 | -1.325 | -0.718 | -1.834 | 4.575 | 4.131 | 77.7 | 21.83 | 24.63 | 1.235 |
| 60 B (48 kbit/s) | -1.472 | -2.194 | -1.147 | -2.567 | 4.483 | 3.810 | 68.6 | 19.37 | 22.20 | 1.580 |
| 40 B (32 kbit/s) | -2.682 | -3.544 | -2.099 | -3.372 | 4.312 | 3.335 | 55.9 | 16.73 | 19.20 | 2.302 |

* Noise: the models are deterministic (same files, same score), so their noise is measured against irrelevant input
  changes: each item encoded twice with different +-1 LSB triangular dither (the `dither` seed of a condition). For
  the reference encoder at 120 B: ODG standard deviation per item 0.002 (largest difference 0.008), basic ODG 0.014 (0.096), MOS-LQO 0.0025
  (largest 0.009), SNR 0.023 dB (FACT).
* Consequences: the item limit of -0.07 ODG is well outside the noise of PEAQ advanced. PEAQ basic moves by up to
  about 0.1 on one item for no perceptual reason. ViSQOL is quiet but insensitive at
  this quality (96 to 80 kbit/s costs only 0.04 MOS-LQO), so it is a weak gate here and PEAQ carries the decision
  (judgement, GUESS).
* GstPEAQ states that it does not meet the BS.1387 conformance requirements; its authors report results close to the
  conformance items. The ITU items are not freely available, so this was not re-checked.

## 3. Corpus

22 items of 20 s, 48 kHz s16 stereo (the guitar item is the 16 s of its track). The repository holds all 22
excerpts as lossless FLAC (`test/perceptual/excerpts/`, 31 MB, credits and licences in NOTICE).

| items | source | note |
| --- | --- | --- |
| 14 from EBU SQAM: castanets (27), glockenspiel (35), harpsichord (40), double bass (11), soprano (44), female speech (49), male speech (50), organ (57), guitar (58), piano (60), choir (64), orchestra (65), pop (69), pop/country (70) | EBU Tech 3253, the FLAC tracks of the EBU test material, first 20 s (guitar: the whole track, 16 s) | transients, tonal, speech, low end, dense spectra. CC BY 4.0 as stated by the EBU quality-control site (the terms page itself was not readable from the machine used) |
| 6 from Kevin MacLeod (incompetech.com): Volatile Reaction, Raving Energy, Werq, Cut and Run, Gonna Start, Vibing Over Venus | MP3, CC BY 4.0, 20 s from 60 s; committed as FLAC | modern genres (rock, techno, funk, electronic, hip-hop beat, jazz) |
| 2 from Holst, Mars, the Bringer of War (Skidmore College Orchestra) | Musopen recording, public domain, from Wikimedia Commons: 20 s from 0:35 and from 1:11 | a quiet and a loud passage of one piece: a pianissimo ostinato that swells to full orchestra, about 35 dB of level range |

Expanding, extending and rebuilding the excerpts: [test/perceptual/README.md](../test/perceptual/README.md).

## 4. Reading the output

`summarize.py BASE COND...` prints three tables:

* mean and worst item of every metric per condition (worst = lowest ODG, MOS-LQO, MMS, SNR, segSNR; highest LSD);
* per metric the paired difference to the baseline: mean, 95 % CI, worst item difference, Wilcoxon p and the number of
  items that are identical. Positive is better for all metrics but LSD;
* with `--gate`, the gate of section 1 with PASS or FAIL per condition. `--items` adds per-item tables.

Read it in this order: identical items (a decoder that is exact on an item scores exactly the same), the worst item
difference (the limit that fails first), then the mean with its CI. An item inside +-0.01 ODG is noise (section 2); one
beyond 0.07 fails. SNR and LSD do not reward what the ear rewards (an encoder without LTPF and TNS scores higher in
SNR), so the PEAQ rows decide.

## 5. Results

Produced by `sh test/perceptual/run.sh test/perceptual/config-full.json`: 18 conditions (the ladder of section 2, both frame
durations, losses, two dither seeds) on the 22 committed items, 48 kHz stereo, reference decoder for the encoder rows, reference encoder for the
decoder rows. ODG is the mean over the items, the worst item in brackets.

Fast encoder against the reference encoder (FACT; `docs/fast-encoder.md` has the same figures):

| frame, bytes per channel | reference | fast | fast minus reference, per item | gate | basic ODG, fast minus reference |
| --- | --- | --- | --- | --- | --- |
| 10 ms, 120 B | -0.181 (-0.361) | -0.178 (-0.346, cut_and_run) | mean +0.003, worst -0.034 (soprano) | PASS | mean +0.008, worst -0.004 |
| 7.5 ms, 90 B | -0.227 (-0.471) | -0.221 (-0.452, cut_and_run) | mean +0.006, worst -0.024 (soprano) | PASS | mean +0.010, worst -0.015 |

The reference encoder's other scores at 10 ms, 120 B are in the table of section 2 (MOS-LQO 4.674, SNR 31.56 dB).

Fast decoder against the reference decoder, on the reference encoder's streams, 10 ms, 120 B (FACT):

| lost frames | ODG reference | ODG fast | largest item difference | MOS-LQO reference | MOS-LQO fast |
| --- | --- | --- | --- | --- | --- |
| 0 % | -0.181 | -0.181 | 0.001 | 4.674 | 4.674 |
| 1 % | -0.228 | -0.228 | 0.003 | 4.666 | 4.666 |
| 5 % | -0.295 | -0.295 | 0.001 | 4.640 | 4.640 |

The fast decoder's 16-bit output is within 6 LSB of the reference decoder's (3 LSB with 5 % lost frames), 85.3 dB SNR
on average and 74.8 dB on the worst item. The lost frames are the same pseudo-random set for the reference and the
fast decoder (`codec.c`), but not the set that `docs/fast-decoder.md` used for its own loss rows, so the loss rows
differ between the two documents by up to 0.02 ODG on the mean; both show no difference between the decoders. The 16
kHz mono decoder scores in `docs/fast-decoder.md` were taken after resampling the output to 48 kHz for PEAQ (ViSQOL in
speech mode); that step is not part of these scripts.

Reading: every decoder difference is inside the noise of section 2. The fast decoder passes the
gate at both frame durations, and so does the fast encoder. Only the 120 B and 90 B points were
evaluated.

## 6. Bluetooth LC3 conformance tests

The LC3 conformance software of the Bluetooth SIG (V1.0.10, from the SIG's web site; its licence forbids distributing
it, so nothing of it is here) compares an encoder, a decoder, or both with the SIG's reference on 9 items, plus
band-limited signals and noise above 20 kHz. A test fails when an item scores over 0.06 ODG away from the reference in
PEAQ advanced, in either direction. It ran with GstPEAQ and the `elc3` and `dlc3` tools of `liblc3/tools`. The tests at
44.1 kHz were left out: these tools do not take that rate.

| tests, 7.5 and 10 ms, 8 to 48 kHz | passed | largest item difference |
| --- | --- | --- |
| encoder | 15 of 15 | 0.05 |
| encoder and decoder | 15 of 15 | 0.05 |
| decoder | 15 of 15 | |

This is not a qualification: that takes the SIG's own process.

To run them with your own copy of the software: `sh test/conformance/run.sh ZIP`
([test/conformance/README.md](../test/conformance/README.md)).

## 7. Limits

* The gate is evaluated on 22 items of music and speech at 48 kHz; it says nothing about other material or the lower
  sampling rates, which the accuracy tests of `test/run.sh` cover instead.
* PEAQ and ViSQOL are models; neither replaces a listening test.
* Nothing here measures CPU, flash or RAM; see the README, `docs/fast-encoder.md`, `docs/fast-decoder.md` and
  `docs/iram-options.md`.
