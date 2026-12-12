# Fast integer encoder

The reference liblc3 encoder computes in `float`. On a chip without an FPU (ESP32-C6) each float operation is a
library call, and 48 kHz stereo does not fit in a 10 ms frame. The default encoder (`lc3_fast_encode = 1`,
`include/lc3_fast.h`) runs on integers from the PCM to the bitstream; `lc3_fast_encode = 0` selects the unmodified
reference encoder, bit-exact with upstream (checked by `test/run.sh`, built only with the reference paths).

## What it does

| stage | reference | fast encoder |
| --- | --- | --- |
| MDCT | float | Q31 FFT, int32 output in Q4 (value x 16) (`lc3_mdct_forward_fx_q4`, `src/mdct_fx.c`) |
| PCM rate above the coded rate | MDCT at the PCM rate, coefficients of the coded band kept and scaled | the same in integers: the scale `sqrt(ns / ns_pcm)` as a Q31 constant (`rescale_fx` in `lc3.c`) |
| band energies, bandwidth detection | float | integer (`energy_fx`, `bwdet_fx`) |
| LTPF, TNS | analysed | off: the frames carry no pitch data and no TNS filter, and stay valid LC3 for any decoder |
| SNS analysis | float | integer, on every frame, gains in Q20 (`lc3_sns_analyze_fx`) |
| spectral shaping, quantisation, coding | float | int32 Q4 (`lc3_spec_analyze_fx`, `lc3_spec_encode_fx`) |

Served: 7.5 and 10 ms frames, 8 to 48 kHz, PCM rate equal to or above the coded rate. LC3 Plus high resolution
(and 2.5 / 5 ms frames) are not served: `lc3_setup_encoder()` returns NULL. The integer tables of the transform are
built on the heap by the first setup of a frame duration and rate (never freed; run setups from one task). The
quantized spectrum and the SNS gains live in statics shared by all encoders, so `lc3_encode()` calls must not run
concurrently. The per-frame code holds no float operation.

## Accuracy and quality

Host gate (`sh test/run.sh`, gcc):

* Integer MDCT against the float MDCT, 7.5 and 10 ms, 16 to 48 kHz: 81.2 to 82.0 dB SNR (floor 60 dB).
* Integer SNS analysis against the float one: same bitstream data on 99.84 % (7.5 ms) and 99.69 % (10 ms) of the
  frames (`test/sns_accuracy.c`).
* Quality gate (`test/quality.c`): fast against reference encoder, both decoded by the reference decoder, 4 generated
  signals (music, speech, noise, sweep) x 8 configurations (10 ms: 48 kHz 120 and 100 B, 44.1 kHz PCM coded as
  48 kHz 130 and 100 B, 24 kHz 60 B, 16 kHz 40 B; 7.5 ms: 48 kHz 90 B, 16 kHz 30 B).
  Limits: SNR loss <= 2.0 dB, segmental SNR loss <= 2.5 dB (both waived above 30 dB), log-spectral distance rise
  <= 1.0 dB. All pass. The negative control (fast side with 40 % fewer bytes) must fail, and does.
* `lc3_fast_encode` 0: bitstream hash over 3 rates x 5 sizes x 4 signals x 400 frames equal to upstream `96a3af0`.

Corpus: 22 items of 20 s (14 EBU SQAM tracks with female and male speech, 6 Creative Commons music tracks, 2
electronic music excerpts), two mono encoders per stereo item, every stream decoded by the reference decoder. PEAQ
basic ODG from GstPEAQ at 48 kHz; SNR against the original for 16 kHz.

| condition | reference | fast | fast minus reference, per item |
| --- | --- | --- | --- |
| 48 kHz, 10 ms, 120 B | ODG -0.222 (worst item -0.718) | ODG -0.222 (-0.702) | ODG worst -0.166 (glockenspiel) |
| 48 kHz, 7.5 ms, 90 B | ODG -0.269 (-0.775) | ODG -0.259 (-0.747) | ODG mean +0.011, worst -0.115 (orchestra) |
| 16 kHz, 10 ms, 40 B | SNR 18.69 dB | SNR 21.32 dB | SNR worst -0.57 dB |
| 16 kHz, 7.5 ms, 30 B | SNR 17.72 dB | SNR 20.07 dB | SNR worst -0.44 dB |
| 48 kHz PCM coded at 16, 24, 32 kHz, 7.5 and 10 ms | | | SNR mean +1.76 to +4.26 dB, worst -0.16 to -0.67 dB |

The fast encoder is often ahead in SNR because it drops LTPF and TNS, which SNR does not reward; the PEAQ rows are
the perceptual comparison. Stress run with ASan and UBSan: 126000 frames of 7 extreme signals at every rate, 20 bytes
to 400 bytes, equal and resampled rates, decoded by both decoders, no failure.

## CPU

ESP32-C6 at 160 MHz, ESP-IDF 5.5.6, `-O2`, default IRAM placement, no radio. Cycle counter around each
`lc3_encode()` of all channels of a frame, interrupts off; 5 rounds over excerpts of the corpus (1 s music, 0.5 s
speech and castanets), a sweep and noise; median frame of the music excerpt, worst steady frame over all signals.

| format | median | worst |
| --- | --- | --- |
| 48 kHz stereo, 10 ms, 120 B per channel | 387.6k cycles, 24.2 % of the frame | 454.4k, 28.4 % (sweep) |
| 48 kHz stereo, 7.5 ms, 90 B per channel | 322.6k cycles, 26.9 % | 370.6k, 30.9 % (sweep) |
| 16 kHz mono, 10 ms, 40 B | 94.0k cycles, 5.9 % | 6.2 % |
| 16 kHz mono, 7.5 ms, 30 B | 82.9k cycles, 6.9 % | 7.3 % |

Instruction counts per mono frame (qemu-system-riscv32, esp32c3 machine, `-icount shift=0`, C6 build of the
encoder): 48 kHz 10 ms 185k (reference encoder 3933k), 7.5 ms 137k (3144k); 16 kHz 10 ms 80k, 7.5 ms 71k; 48 kHz PCM
coded at 16 kHz 111k (10 ms) and 95k (7.5 ms), at 32 kHz 148k (10 ms).

## Changes to upstream files

Everything is under `liblc3/`; each modified file has a "Modified by cataphract" first line and is listed in NOTICE.

* `include/lc3_private.h`: the macros `LC3_REFERENCE_PATHS`, `LC3_ENCODER`, `LC3_DECODER`; decoder fields of the fast
  decoder.
* `src/lc3.c`: `lc3_fast_encode`; `struct side_data.fast`; the integer branch in `load_s16()`; the block "Fast
  encoder" before `analyze()`; in `analyze()` the LTPF skip and the call of `analyze_fast()`; in `encode()` the
  `lc3_spec_encode_fx` call; the setup and encode checks of the served configurations.
* `src/spec.c`, `src/spec.h`, `src/sns.c`, `src/sns.h`: integer functions appended at the end, declarations appended.
* `src/mdct_fx.c`, `src/mdct_fx.h`: files of this component.

When merging an upstream release, `test/run.sh` must pass and `test_apps/build.sh` must find the per-frame
functions in IRAM; rename entries in `linker.lf.in` if upstream renamed a function listed there.
