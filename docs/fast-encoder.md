# Fast integer encoder

The original encoder of Google's liblc3, the "float encoder" below, computes in `float`. On a chip without an FPU (ESP32-C6) each float operation is a
library call, and 48 kHz stereo does not fit in a 10 ms frame. The default encoder (`lc3_fast_encode = 1`,
`include/lc3_fast.h`) runs on integers from the PCM to the bitstream; `lc3_fast_encode = 0` selects the unmodified
float encoder, bit-exact with upstream (checked by `test/run.sh`, built only with the float paths).

## What it does

| stage | float encoder | fast encoder |
| --- | --- | --- |
| MDCT | float | Q31 FFT, int32 output in Q4 (value x 16) (`lc3_mdct_forward_fx_q4`, `src/mdct_fx.c`) |
| PCM rate above the coded rate | MDCT at the PCM rate, coefficients of the coded band kept and scaled | the same in integers: the scale `sqrt(ns / ns_pcm)` as a Q31 constant (`rescale_fx` in `lc3.c`) |
| band energies, bandwidth detection | float | integer (`energy_fx`, `bwdet_fx`) |
| LTPF analysis | float correlations | integer (`lc3_ltpf_analyse_fx`); left out, with no pitch signalled, at bitrates where the filter of the decoder has a null gain (48 kHz from 110 B in 10 ms, 83 B in 7.5 ms) |
| TNS analysis and filter | float | integer (`lc3_tns_analyze_fx`): normalized autocorrelation, Schur recursion, lattice |
| SNS analysis | float | integer, on every frame, gains in Q20 (`lc3_sns_analyze_fx`) |
| spectral shaping, quantisation, coding | float | int32, Q4 with up to 16 more bits in quiet frames (`lc3_spec_analyze_fx`, `lc3_spec_encode_fx`) |

Served: 7.5 and 10 ms frames, 8 to 48 kHz, PCM rate equal to or above the coded rate. LC3 Plus high resolution
(and 2.5 / 5 ms frames) are not served: `lc3_setup_encoder()` returns NULL. The integer tables of the transform are
built on the heap by the first setup of a frame duration and rate (never freed; run setups from one task). The
quantized spectrum and the SNS gains live in statics shared by all encoders, so `lc3_encode()` calls must not run
concurrently. The per-frame code computes on integers.

## Accuracy and quality

Host gate (`sh test/run.sh`, gcc):

* Integer MDCT against the float MDCT, 7.5 and 10 ms, 16 to 48 kHz: 91.0 to 92.3 dB SNR (floor 60 dB).
* Integer SNS analysis against the float one: same bitstream data on 99.83 % (7.5 ms) and 99.69 % (10 ms) of the
  frames, in near silence on 97.78 % and 95.32 % (`test/sns_accuracy.c`).
* Integer TNS analysis against the float one: same filters on over 99.6 % of the frames that use one, never more than
  one quantization step away; filtered spectrum within 99 dB (`test/tns_accuracy.c`).
* Integer noise level against the float one: the same on at least 99.9 % of random spectra (`test/noise_accuracy.c`).
* Integer LTPF analysis against the float one, on frames that are not quiet: same pitch flag and same activation on at
  least 99.9 %, pitch index within 1 on at least 99.9 % (`test/ltpf_accuracy.c`).
* Quality gate (`test/quality.c`): fast against float encoder, both decoded by the float decoder, 4 generated
  signals (music, speech, noise, sweep) x 8 configurations (10 ms: 48 kHz 120 and 100 B, 44.1 kHz PCM coded as
  48 kHz 130 and 100 B, 24 kHz 60 B, 16 kHz 40 B; 7.5 ms: 48 kHz 90 B, 16 kHz 30 B).
  Limits: SNR loss <= 2.0 dB, segmental SNR loss <= 2.5 dB (both waived above 30 dB), log-spectral distance rise
  <= 1.0 dB. All pass. The negative control (fast side with 40 % fewer bytes) must fail, and does.
* `lc3_fast_encode` 0: bitstream hash over 3 rates x 5 sizes x 4 signals x 400 frames equal to upstream `96a3af0`.

Corpus: 22 items of 20 s, the guitar item 16 s (14 EBU SQAM tracks with female and male speech, 6 Creative Commons
music tracks, 2 orchestral excerpts of Holst's Mars; committed as FLAC in `test/perceptual/excerpts/`), two mono encoders per stereo item, every stream decoded by the float decoder. PEAQ
advanced ODG from GstPEAQ at 48 kHz. The lower rates are covered by the conformance tests (quality-eval.md, section 6).

| condition | float encoder | fast encoder | fast minus float, per item |
| --- | --- | --- | --- |
| 48 kHz, 10 ms, 120 B | ODG -0.181 (worst item -0.361) | ODG -0.174 (-0.346) | ODG mean +0.007, worst -0.002 (castanets) |
| 48 kHz, 7.5 ms, 90 B | ODG -0.227 (-0.471) | ODG -0.217 (-0.451) | ODG mean +0.010, worst +0.000 (glockenspiel) |

How the PEAQ scores are produced, with the tools, corpus and acceptance gate: [quality-eval.md](quality-eval.md).

Stress run with ASan and UBSan: 67200 frames of 8 extreme signals at every rate, 20 to 400 bytes, equal and resampled
rates, decoded by the fast decoder with lost frames. One report besides shifts of negative values: on artificial
full-scale input the 64-bit state of the 50 Hz high-pass filter of the LTPF analysis (`filter_hp50`, upstream code)
overflows. It can only disturb the pitch of those frames; the stream stays valid.

## CPU

ESP32-H2 at 96 MHz, `test_apps/h2_bench`, mean cycles per frame (all channels), and instructions per frame from
`test/qemu` (mean, worst):

| case | H2 cycles | instructions, mean | worst |
| --- | --- | --- | --- |
| 48 kHz stereo music, 10 ms, 120 B | 354k | 300k | 361k |
| 48 kHz stereo speech, 10 ms, 120 B | 360k | 304k | 368k |
| 48 kHz stereo music, 7.5 ms, 90 B | 287k | 242k | 294k |
| 32 kHz mono music, 10 ms, 80 B | | 178k | 217k |
| 24 kHz mono speech, 10 ms, 60 B | | 156k | 181k |
| 16 kHz mono speech, 10 ms, 40 B | 150k | 128k | 148k |
| 8 kHz mono speech, 10 ms, 30 B | | 102k | 116k |

The LTPF analysis runs in the mono cases only: about 55k instructions of the 16 kHz case.

`CONFIG_LC3_ENCODER_LTPF=n` leaves the analysis out (the `_noltpf` cases of the benchmarks):

| | with LTPF | without |
| --- | --- | --- |
| instructions per frame, 48 kHz stereo music, 120 B | 300k | 299k |
| instructions per frame, mono at 32, 24, 16, 8 kHz | 178k, 156k, 128k, 102k | 112k, 93k, 71k, 52k |
| H2 cycles per frame, 48 kHz stereo music, 120 B | 354k | 352k |
| H2 cycles per frame, 16 kHz mono speech | 150k | 85k |
| code in internal RAM (default placement; with LTPF in internal RAM 22.0 kB) | 19.0 kB | 18.8 kB |
| flash | 78.6 kB | 73.7 kB |
| state per channel, 48 kHz, 10 ms | 1348 B | 656 B |
| state per channel, 16 kHz, 10 ms | 868 B | 256 B |
| conformance tests, encoder and encoder with decoder (quality-eval.md, section 6) | 30 of 30 | 8 of 30 |

The 8 tests are those at 48 kHz and 96 kbit/s or more, where the streams are identical. Largest item difference from the
SIG reference encoder (`LC3.exe`) in the others: 0.69 ODG at 8 kHz, 0.61 at 16 kHz, 0.26 at 24 kHz, 0.23 at 32 kHz, 0.13 at 48 kHz.

The figures below, on the ESP32-C6, were measured on an encoder without TNS and LTPF.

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
encoder): 48 kHz 10 ms 185k (float encoder 3933k), 7.5 ms 137k (3144k); 16 kHz 10 ms 80k, 7.5 ms 71k; 48 kHz PCM
coded at 16 kHz 111k (10 ms) and 95k (7.5 ms), at 32 kHz 148k (10 ms).
