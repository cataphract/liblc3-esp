# Fast integer decoder

The reference liblc3 decoder computes in `float` from the dequantized spectrum to the PCM. The ESP32-C6 has no FPU
(RV32IMAC; ESP-IDF builds with `-march=rv32imac_zicsr_zifencei`, and `__addsf3`, `__mulsf3` and the other soft-float
helpers are linked to the C6 ROM through `esp32c6.rom.rvfp.ld`), so each float operation is a library call. The
default decoder (`lc3_fast_decode = 1`, `include/lc3_fast.h`) is an integer decoder; `lc3_fast_decode = 0` selects
the reference decoder, bit-exact with upstream (checked by `test/run.sh`, built only with the reference paths).

## What it does

`lc3_setup_decoder()` reads `lc3_fast_decode`; each decoder keeps the choice made at its setup. The fast decoder serves
7.5 and 10 ms frames when the PCM rate equals the coded rate (no LC3 Plus high-resolution mode); for any other
configuration `lc3_setup_decoder()` returns NULL, in every build. The bitstream parsing, side data and PLC decisions are the reference code, so every frame
the reference accepts is accepted (and every frame it rejects goes to concealment the same way).

| stage | reference | fast decoder |
| --- | --- | --- |
| spectrum (arithmetic decoding, residual, LSB, noise fill) | float | int32 in Q4 of the quantized units: the same values, exact (`lc3_spec_decode_fx`) |
| global gain | float `10^(g/28)` | log2 in Q19, added to the SNS gains (`lc3_spec_gain_log2_fx`) |
| TNS | float lattice | int32 lattice, reflection coefficients in Q15 (exact table values), one `mulh` per product; input scaled to 7 bits of headroom (`lc3_tns_synthesize_fx`) |
| SNS | float codebook, interpolation, `exp2` | integer unquantize (shared with the fast encoder), band interpolation in Q19, `exp2` from a table (`lc3_sns_synthesize_fx`) |
| spectral shaping | float multiply | block floating point: one exponent per frame from a per-band upper bound of the L1 norm, one `mulh` per coefficient (`shape_fx` in `lc3.c`) |
| inverse MDCT | float FFT | the Q31 FFT of the integer MDCT (`mdct_fx.c`), Q31 rotations, Q30 window, Q10 overlap buffer (`lc3_mdct_inverse_fx`) |
| LTPF | float FIR/IIR | Q31 coefficient tables, Q10 samples, Q30 fading gain (`lc3_ltpf_synthesize_fx`) |
| PLC | float attenuation | Q30 attenuation (`lc3_plc_synthesize_fx`) |
| PCM output | float to int | rounding shifts from Q10 (16 and 24 bit); float output converts at the end |

The qemu profile below shows no soft-float call per frame in the fast decoder (all six streams, including the one with lost frames).

The decoder state (`xh`, `xs`, `xd`, `xg`) keeps its size; the fast decoder stores int32 in the same buffers. The integer
tables of the transform are built on the heap by the first setup of a frame duration and rate, shared with the fast
encoder and never freed: run setups from one task. Decoders share no other state; `lc3_decode()` calls on different
decoders may run concurrently.

## Profile of the reference and the fast decoder

Instruction counts per frame from qemu-riscv32 (user mode) running the C6 build (`riscv32-esp-elf-gcc`, IDF flags,
-O2) with the C6 ROM soft-float mapped at its ROM addresses, so the soft-float routines are counted too. Streams
encoded by the reference encoder, 10 ms frames, 300 frames each; mean and worst frame. Stereo counts both channels.

| stream | reference mean | reference worst | fast mean | fast worst | ratio (mean) |
| --- | --- | --- | --- | --- | --- |
| 16 kHz mono 40 B, speech | 393.8k | 724.1k | 50.2k | 84.2k | 7.8 |
| 16 kHz mono 40 B, speech, 5 % lost | 385.8k | 724.1k | 48.5k | 84.2k | 8.0 |
| 16 kHz mono 40 B, music | 349.9k | 545.4k | 44.2k | 69.0k | 7.9 |
| 48 kHz stereo 120 B, music | 2136.2k | 3138.9k | 207.2k | 291.4k | 10.3 |
| 48 kHz stereo 100 B, male speech (LTPF on) | 3119.4k | 6295.5k | 382.6k | 821.5k | 8.2 |
| 48 kHz stereo 120 B, castanets (TNS) | 2004.8k | 3213.6k | 198.6k | 293.4k | 10.1 |

The reference runs about 90 % of its instructions in soft-float (on 48 kHz music `mulsf3` and its normalisation
about 34 %, `addsf3` about 25 %).

Per stage, from builds with `-fno-inline` (counts per frame; called routines and soft-float charged to the stage that
calls them; "SNS + gain" includes the spectral shaping; 300 frames, no lost frames):

| stage | 16 kHz speech ref | fast | 48 kHz stereo speech ref | fast | 48 kHz stereo music ref | fast |
| --- | --- | --- | --- | --- | --- | --- |
| bitstream, arithmetic decoding, noise fill | 21.6k | 12.0k | 106.9k | 60.3k | 146.0k | 77.8k |
| SNS + global gain + shaping | 76.6k | 18.4k | 171.1k | 49.2k | 174.5k | 54.0k |
| TNS | 15.1k | 1.4k | 135.6k | 14.2k | 53.3k | 5.5k |
| inverse MDCT | 199.2k | 33.0k | 1513.7k | 260.8k | 1671.9k | 259.2k |
| LTPF | 67.1k | 11.4k | 1107.7k | 158.0k | 2.2k | 0.9k |
| PCM store | 13.8k | 1.6k | 82.8k | 9.7k | 87.0k | 9.7k |
| other (frame glue, PLC) | 0.4k | 2.6k | 1.0k | 3.9k | 1.1k | 2.7k |
| total | 393.8k | 80.4k | 3118.8k | 556.0k | 2136.0k | 409.7k |

The `-fno-inline` totals are higher than the -O2 ones above (call overhead); use them for the shares only.

Board timings: see "Board measurements" below (generated signals, not the streams above, so cycles and instruction
counts do not compare one to one).

## Cost and accuracy per stage

| stage | CPU (instructions per frame, from the qemu profile) | accuracy | memory |
| --- | --- | --- | --- |
| integer spectrum decoding and noise fill (Q4) | 16 kHz speech 21.6k -> 12.0k | exact (same values) | flash only |
| integer PCM store | 13.8k -> 1.6k (16 kHz) | exact for the same input | flash only |
| integer inverse MDCT | 16 kHz 199k -> 33k; 48 kHz stereo 1.51-1.67M -> 260k | with the shaping, the error source: spectrum SNR 96.6-101.7 dB, PCM in 24 bits 96.6-99.8 dB | heap: Q30 window 0.8 KB (16 kHz) to 2.5 KB (48 kHz), plus the Q31 FFT tables when no fast encoder runs at that rate (host: 3.7 KB in all at 16 kHz, 10.8 KB at 48 kHz) |
| integer SNS, gain in log2, block-float shaping | 16 kHz 77k -> 18k; 48 kHz stereo 171-175k -> 49-54k | see above | flash: `exp2` table |
| integer LTPF | 16 kHz speech 67k -> 11k; 48 kHz stereo speech 1108k -> 158k | in the PCM numbers below | flash: Q31 tables 1.3 KB |
| integer TNS | 15k -> 1.4k (16 kHz); 136k -> 14k (48 kHz speech) | in the PCM numbers below | none |
| integer PLC | negligible per frame | 5 % loss gives the same SNR as no loss | none |

No bit-exact change gives a large gain: the reference cost is soft-float arithmetic, and the stages that are exact
(spectrum decoding, noise fill, PCM store) are about 9 % of the reference decoder at 16 kHz.

## Closeness to the reference decoder

Host (gcc), the same bitstreams decoded by both decoders, 22 items of 20 s (14 EBU SQAM tracks with the female and
male speech items, 6 Creative Commons music tracks, 2 electronic music excerpts), encoded by the reference
encoder: 48 kHz stereo at 120 bytes per channel, and 16 kHz mono at 40 bytes. Losses are seeded per frame
(1 % and 5 % of the frames).

| | 48 kHz stereo 120 B | 16 kHz mono 40 B |
| --- | --- | --- |
| SNR fast vs reference, 16-bit PCM, mean / worst item | 85.3 / 75.0 dB | 85.2 / 74.3 dB |
| max sample deviation (LSB of 16 bits) | 6 (castanets), 1 to 3 on the other items | 1 |
| the same with 1 % and 5 % lost | unchanged (85.3 / 75.0 dB, max 6) | unchanged (85.2 / 74.4 dB, max 1) |
| spectrum after TNS and shaping (before the inverse MDCT) | 96.6 to 100.7 dB | 98.4 to 101.7 dB |

The worst SNRs are on quiet items (orchestra, organ, mars_quiet) where the deviation is one rounding step of the
16-bit output; in 24-bit PCM the gate measures 96.6 to 99.8 dB.

Perceptual scores against the original (PEAQ basic ODG from GstPEAQ, ViSQOL v3; 16 kHz scored by PEAQ after
upsampling to 48 kHz and by ViSQOL in speech mode; means over the 22 items):

| condition | ODG reference | ODG fast | largest item difference | ViSQOL reference | ViSQOL fast | largest item difference |
| --- | --- | --- | --- | --- | --- | --- |
| 48 kHz stereo 120 B | -0.222 | -0.222 | 0.002 | 4.674 | 4.674 | 0.000 |
| 48 kHz, 1 % lost | -0.735 | -0.735 | 0.007 | 4.668 | 4.668 | 0.000 |
| 48 kHz, 5 % lost | -1.513 | -1.515 | 0.013 | 4.639 | 4.639 | 0.000 |
| 16 kHz mono 40 B | -2.359 | -2.357 | 0.013 | 4.262 | 4.262 | 0.001 |
| 16 kHz, 1 % lost | -2.665 | -2.663 | 0.013 | 4.198 | 4.198 | 0.001 |
| 16 kHz, 5 % lost | -3.223 | -3.222 | 0.011 | 4.063 | 4.063 | 0.001 |

Speech items at 16 kHz: female speech ODG -2.701 / -2.700, ViSQOL 4.583 / 4.583; male speech -2.752 / -2.753,
4.547 / 4.546 (reference / fast).

Per-optimization quality: the exact stages add no error; the others were measured together. The spectrum before the
inverse MDCT (after TNS, SNS and shaping) is at 96.6 to 101.7 dB from the reference one, and the PCM in 24 bits at 97
to 100 dB, so the inverse MDCT and LTPF add little; in 16 bits the output rounding dominates.

Host gate (`test/decode_accuracy.c` in `test/run.sh`): generated signals (tones, modulated noise, sweep, bursts,
voiced harmonics), 7.5 and 10 ms, 16/24/32/48 kHz, mono and stereo, 0 and 5 % loss: SNR >= 70 dB and max deviation
<= 16 LSB (measured 80.9 to 90.4 dB, max 7); random payloads decode with the same status as the reference and
91.8 dB; a decoder with PCM rate other than the coded rate stays identical to the reference. `test/decode_dump.c`
checks that `lc3_fast_decode` 0 decodes bit-exact with upstream (PCM hash, with lost frames).

## Board measurements

ESP32-C6 at 160 MHz, `test_apps/c6_decode` built with ESP-IDF 5.5.6 (only the app image written at 0x10000), no radio running, task on core 0 at priority 19, 300 frames per case, all channels of a
frame timed together (`esp_timer_get_time()`, `esp_cpu_get_cycle_count()`), interrupts on. Each case ran twice per
build with the same means (within 1 %); the table gives the second round. Lost: 13 of 300 frames (4.3 %).

| case | reference mean / worst | fast, code in flash, mean / worst | fast, `CONFIG_LC3_DECODER_HOT_IN_IRAM`, mean / worst |
| --- | --- | --- | --- |
| 16 kHz mono 40 B, voiced | 4200 / 5640 us (672k cycles) | 491 / 716 us (78.4k) | 489 / 614 us (78.2k) |
| 16 kHz mono 40 B, voiced, 13 lost | 4111 / 5629 us | 475 / 686 us | 474 / 612 us |
| 48 kHz stereo 120 B, music-like | 16277 / 16571 us (2604k) | 1514 / 1838 us (242.1k) | 1514 / 1557 us (242.2k) |
| 48 kHz stereo 120 B, music-like, 13 lost | 16157 / 16428 us | 1483 / 1817 us | 1483 / 1549 us |
| 48 kHz stereo 100 B, voiced (LTPF on every frame) | 40049 / 45730 us (6408k) | 5479 / 5963 us (876.5k) | 5475 / 5952 us (875.9k) |
| 48 kHz stereo 100 B, voiced, 13 lost | 38940 / 45739 us | 5282 / 5963 us | 5278 / 5952 us |

The reference decoder takes 42 % of the CPU for 16 kHz mono and does not fit 48 kHz stereo in a 10 ms frame (16 to
40 ms). Fast decoder: 4.9 % for 16 kHz mono, 15 % for 48 kHz stereo music and 55 % for 48 kHz stereo with LTPF active on
every frame (the LTPF filter is the largest stage there; see the profile above). With the reference build in the
IRAM image (where `lc3_decode` itself is in IRAM) the reference means drop by 1 to 3 %.

IRAM placement (`CONFIG_LC3_DECODER_HOT_IN_IRAM`): the means do not change; the worst frames drop by 0.1 to 0.3 ms
(16 kHz, 48 kHz music) and not at all on the LTPF case, without radio load. The internal RAM cost and the cycle
counts with interrupts off are in the README (Build options).

## Board run

`test_apps/c6_decode` encodes generated signals once, then decodes them with `lc3_fast_decode` 0 and 1 on a task
pinned to core 0 at priority 19 and prints, every few seconds, one line per configuration:

```
C6_DECODE 16k mono 40 B (voiced)     fast 1,   0 lost of 300:   ... us per frame (worst ...), ... cycles (worst ...)
```

for 16 kHz mono 40 B, 48 kHz stereo 120 B (music-like) and 100 B (voiced, LTPF), no loss and 5 % lost. Build and
flash (default placement, then the IRAM option):

```
idf.py -C test_apps/c6_decode -B test_apps/c6_decode/build flash monitor
idf.py -C test_apps/c6_decode -B test_apps/c6_decode/build-iram -D SDKCONFIG=test_apps/c6_decode/build-iram/sdkconfig \
    -D SDKCONFIG_DEFAULTS="test_apps/c6_decode/sdkconfig.defaults;test_apps/c6_decode/sdkconfig.iram" flash monitor
```

The streams come from the reference encoder (several seconds of setup at 48 kHz stereo), so that the voiced streams
carry LTPF data; built without `CONFIG_LC3_REFERENCE_PATHS`, or with `C6_STREAM_FAST=1` in the environment of the
build, they come from the fast encoder and only the fast decoder is timed. Each line ends with a checksum of the
decoded PCM. `idf.py flash` writes the test app's own partition table and bootloader; on a board that keeps other
data (NVS, data partitions), build with that board's partition table and write only the app image at its offset.

## Changes to upstream files

* `include/lc3_private.h`: `fast`, `fast_e`, `fast_alpha` in `struct lc3_decoder`, before `float x[1]`.
* `src/lc3.c`: `lc3_fast_decode`; the block before "Return size needed for a decoder" (the integer store functions,
  `decode_fx`, `shape_fx`, `synthesize_fx`, `decode_fast`); in `lc3_hr_setup_decoder()` the `fast` selection after
  the `memset`; in `lc3_decode()` the call of `decode_fast()` after the parameter checks; `#if LC3_ENCODER` /
  `LC3_DECODER` around the encoder and decoder sections and `#if LC3_REFERENCE_PATHS` around the reference code.
* `src/spec.c`, `src/tns.c`, `src/sns.c`, `src/ltpf.c`, `src/plc.c`: integer synthesis functions appended at the end;
  declarations appended to the headers.
* `src/mdct_fx.c` (this component): the inverse transform and `iwin` in `struct fx_tab`.
