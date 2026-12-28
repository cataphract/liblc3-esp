# liblc3-esp

[liblc3](https://github.com/google/liblc3) (LC3 / LC3 Plus codec, Apache-2.0)
as an ESP-IDF component, with a fast integer encoder and decoder:

* On chips without an FPU (ESP32-C6, ESP32-H2) they make LC3 practical: the
  float code of liblc3 is many times slower there.
* On the ESP32-S3, which has an FPU, they are still faster than the float code,
  and assembly kernels for its vector instructions, on by default, make them
  faster again: 48 kHz stereo encoding takes 8 % of one core, instead of 48 %
  for the float code of liblc3 ([figures](#performance)).

Verified on these three chips; others are untested. The upstream tree is under
`liblc3/` (base v1.1.3, `96a3af0`); our changes are listed in [NOTICE](NOTICE).

## Use

Add the released component,
[cataphract/liblc3](https://components.espressif.com/components/cataphract/liblc3)
in the ESP Component Registry:

```sh
idf.py add-dependency "cataphract/liblc3^2.0.0"
```

This writes the dependency to `main/idf_component.yml` (`--path` selects
another component); written by hand:

```yaml
dependencies:
  cataphract/liblc3: "^2.0.0"
```

The component that calls the codec lists `liblc3` in its `REQUIRES` (or
`PRIV_REQUIRES`):

```cmake
idf_component_register(SRCS "main.c" REQUIRES liblc3)
```

To use an unreleased version, take it from this repository instead;
`--git-ref` is a tag or a full commit hash:

```sh
idf.py add-dependency --git https://github.com/cataphract/liblc3-esp.git --git-ref <tag or commit> lc3
```

or by hand:

```yaml
dependencies:
  lc3:
    git: https://github.com/cataphract/liblc3-esp.git
    version: <tag or commit>
```

The dependency is named `lc3` here, so `REQUIRES` lists `lc3` instead of
`liblc3`.

Enable `CONFIG_LC3_ENCODER` and/or `CONFIG_LC3_DECODER` and use the API of
`lc3.h`. The fast encoder and decoder are the default; the two switches of
`include/lc3_fast.h`, read at setup, select the original float code instead. The
setup calls return NULL for a configuration the selected path does not serve;
there is no fallback.

| switch | 1 (default) | 0 |
| --- | --- | --- |
| `lc3_fast_encode` | integer encoder: 7.5 and 10 ms frames, 8 to 48 kHz, PCM rate equal to or above the coded rate | float encoder of liblc3; needs `CONFIG_LC3_REFERENCE_PATHS` |
| `lc3_fast_decode` | integer decoder: 7.5 and 10 ms frames, PCM rate equal to the coded rate | float decoder of liblc3; needs `CONFIG_LC3_REFERENCE_PATHS` |

Encoders share static scratch: `lc3_encode()` calls must not run concurrently.
Decoders share no per-frame state.

Two other codecs serve for comparison here:

* the **float encoder / decoder**: the original floating-point code of Google's liblc3, kept in this repository
  (`CONFIG_LC3_REFERENCE_PATHS`, switches at 0). The quality and speed figures compare the fast code with it.
* the **SIG reference codec**: `LC3.exe`, the program of the Bluetooth SIG's conformance test software. It is not in this
  repository; only the conformance tests compare with it.

The fast paths show no measurable quality loss against the float code (0.01 ODG
is within noise). Test set: 22 items of up to 20 s of EBU SQAM, Creative Commons
music and orchestra (committed as FLAC), PEAQ advanced ODG from GstPEAQ.

Encoder (streams decoded by the float decoder, 48 kHz). ODG, mean over the
items (worst item):

| frame, bytes per channel | float encoder | fast encoder |
| --- | --- | --- |
| 10 ms, 120 B | -0.181 (-0.361) | -0.174 (-0.346) |
| 7.5 ms, 90 B | -0.227 (-0.471) | -0.217 (-0.451) |

The fast encoder and decoder pass the encoder, decoder and encoder-decoder tests of the Bluetooth LC3 conformance
software (V1.0.10), which compares with the SIG reference codec, at 8, 16, 24, 32 and 48 kHz, 7.5 and 10 ms (run with GstPEAQ; not a qualification). See
[docs/quality-eval.md](docs/quality-eval.md).

Decoder (decoding the float encoder's streams to 16-bit PCM):

| condition | ODG float decoder | ODG fast decoder | SNR fast vs float decoder, mean / worst item | max deviation |
| --- | --- | --- | --- | --- |
| 48 kHz stereo, 120 B | -0.181 | -0.181 | 85.3 / 75.0 dB | 6 LSB |
| 16 kHz, 40 B | -1.465 | -1.465 | 85.2 / 74.3 dB | 1 LSB |

Details and measurement methods: [docs/fast-encoder.md](docs/fast-encoder.md),
[docs/fast-decoder.md](docs/fast-decoder.md).

## Benchmarks

CI fails when the fast encoder or decoder needs over 2 % more instructions, RAM or code in internal RAM, or over 5 %
more flash, than the committed baselines: [docs/benchmarks.md](docs/benchmarks.md).

## Quality evaluation

`test/perceptual/` scores the fast encoder and decoder against the float ones with PEAQ (GstPEAQ), ViSQOL,
SNR, segmental SNR and spectral distance, with paired differences, confidence intervals and an acceptance
gate, on 22 excerpts of music and speech stored here as FLAC (credits in [NOTICE](NOTICE)). `sh test/perceptual/run.sh`
runs it in a docker image, which is the only requirement; it is not part of `test/run.sh` or CI. Method, tool
validation, corpus and the results: [docs/quality-eval.md](docs/quality-eval.md); how to run it:
[test/perceptual/README.md](test/perceptual/README.md).

## Performance

### Float code, integer code and vector kernels on the ESP32-S3

Share of one core at 240 MHz, mean over the frames, all channels, measured on a board with `test_apps/bench` (ESP-IDF 5.5.6,
default flash and cache settings, no radio). The float code is the original one of Google's liblc3, which uses the FPU. The integer C
code is the fast code with `CONFIG_LC3_XTENSA_SIMD` off; the vector kernels give the same output bit for bit.

| case | float code (FPU) | integer C code | vector kernels (default) |
| --- | --- | --- | --- |
| encode 48 kHz stereo music, 10 ms, 120 B | 48.2 % | 18.0 % | 8.3 % |
| encode 48 kHz stereo music, 7.5 ms, 90 B | 53.2 % | 19.2 % | 9.2 % |
| encode 16 kHz mono speech, 10 ms, 40 B | 17.3 % | 7.3 % | 2.9 % |
| decode 48 kHz stereo music, 10 ms, 120 B | 11.0 % | 10.0 % | 7.0 % |
| decode 48 kHz stereo music, 7.5 ms, 90 B | 11.5 % | 10.5 % | 7.1 % |
| decode 16 kHz mono speech, 10 ms, 40 B | 2.6 % | 2.4 % | 1.6 % |

The float code and the decoders ran from flash, the integer encoder from internal RAM. Cycles, memory cost and how the
kernels work: [docs/xtensa-simd.md](docs/xtensa-simd.md).

### Comparison with esp_audio_codec

`esp_audio_codec` is Espressif's codec library, a binary; its GMF component `gmf_audio` uses it for LC3. Version 2.7.0
was measured here, on an ESP32-S3 and an ESP32-C6. It has no build for the ESP32-H2.

* CPU, default options: on the S3 our encoder needs 12 times fewer cycles and our decoder 3 times fewer; on the C6 4.6 to
  6.5 and 1.5 to 2.3 times fewer. Its encoder does not reach real time at 48 kHz stereo on either, with the default cache and flash
  settings.
* RAM: ours needs more internal RAM in every configuration.
* Flash: ours is 10 to 23 % smaller.
* Quality: its encoder is close to ours. Its decoder makes large errors in some frames, up to full-scale noise, on 4
  to 6 of the 22 test items; ours does on none.

ESP32-S3 at 240 MHz, encoder:

| | per-frame code in | flash image | CPU 48 kHz stereo 120 B | CPU 16 kHz mono 40 B | RAM 48 kHz stereo 120 B | RAM 16 kHz mono 40 B |
| --- | --- | --- | --- | --- | --- | --- |
| esp_audio_codec 2.7.0 | flash | 92.1 kB | 102 % (not real time) | 33.2 % | 13.4 kB | 7.4 kB |
| esp_audio_codec 2.7.0, larger caches (a) | flash | 92.1 kB | 73.2 % | 19.9 % | 13.4 kB | 7.4 kB |
| liblc3-esp | IRAM, LTPF in flash (default) | 83.1 kB | 8.3 % | 2.9 % | 47.0 kB | 41.4 kB |
| liblc3-esp | flash | 83.1 kB | 30.8 % | 14.9 % | 15.7 kB | 10.2 kB |

ESP32-S3 at 240 MHz, decoder:

| | per-frame code in | flash image | CPU 48 kHz stereo 120 B | CPU 16 kHz mono 40 B | RAM 48 kHz stereo 120 B | RAM 16 kHz mono 40 B |
| --- | --- | --- | --- | --- | --- | --- |
| esp_audio_codec 2.7.0 | flash | 76.0 kB | 19.8 % | 5.1 % | 15.8 kB | 7.6 kB |
| esp_audio_codec 2.7.0, larger caches (a) | flash | 76.0 kB | 18.6 % | 3.9 % | 15.8 kB | 7.6 kB |
| liblc3-esp | flash (default) | 65.2 kB | 7.0 % | 1.6 % | 28.9 kB | 8.9 kB |
| liblc3-esp | IRAM | 65.2 kB | 6.8 % | 1.5 % | 42.0 kB | 22.1 kB |

(a) With the settings of Espressif's own test: 32 kB instruction cache, 64 kB data cache, QIO flash. Ours takes 8.1 % and 2.8 %
(encoder), 6.8 % and 1.5 % (decoder) with them. The README of `esp_audio_codec` gives 46.57 % for the encoder at 48 kHz
stereo, a figure unchanged since version 2.3.0; on our board versions 2.3.0 to 2.5.0 take 37 to 38 %. The
quality of 2.5.0, the one of these that was scored, is lower than that of 2.7.0.

ESP32-C6 at 160 MHz, encoder:

| | per-frame code in | flash image | CPU 48 kHz stereo 120 B | CPU 16 kHz mono 40 B | RAM 48 kHz stereo 120 B | RAM 16 kHz mono 40 B |
| --- | --- | --- | --- | --- | --- | --- |
| esp_audio_codec 2.7.0 | flash | 100.6 kB | 143 % (not real time) | 41.6 % | 12.7 kB | 6.8 kB |
| liblc3-esp | IRAM, LTPF in flash (default) | 79.2 kB | 22.1 % | 9.1 % | 40.7 kB | 35.5 kB |
| liblc3-esp | flash | 79.2 kB | 33.2 % | 14.3 % | 15.1 kB | 9.8 kB |

ESP32-C6 at 160 MHz, decoder:

| | per-frame code in | flash image | CPU 48 kHz stereo 120 B | CPU 16 kHz mono 40 B | RAM 48 kHz stereo 120 B | RAM 16 kHz mono 40 B |
| --- | --- | --- | --- | --- | --- | --- |
| esp_audio_codec 2.7.0 | flash | 82.0 kB | 30.3 % | 4.9 % | 15.2 kB | 7.1 kB |
| liblc3-esp | flash (default) | 63.4 kB | 13.1 % | 3.2 % | 28.4 kB | 8.9 kB |
| liblc3-esp | IRAM | 63.4 kB | 13.0 % | 3.2 % | 41.0 kB | 21.4 kB |

Quality: PEAQ advanced ODG over the 22 items of [docs/quality-eval.md](docs/quality-eval.md), mean, and in brackets the largest loss of an item
against the float code. The encoders were judged through the float decoder, the decoders on the streams of the float
encoder:

| | float code | encoder, liblc3-esp | encoder, esp_audio_codec | decoder, liblc3-esp | decoder, esp_audio_codec |
| --- | --- | --- | --- | --- | --- |
| 48 kHz, 120 B | -0.181 | -0.174 (-0.002) | -0.183 (-0.032) | -0.181 (0.000) | -0.217 (-1.058) |
| 48 kHz, 100 B | -0.411 | -0.410 (-0.005) | -0.418 (-0.074) | -0.411 (-0.001) | -0.484 (-1.791) |
| 16 kHz, 40 B | -1.465 | -1.466 (-0.007) | -1.471 (-0.057) | -1.465 (-0.003) | -1.527 (-0.840) |

The noise of its decoder comes mostly where the sound turns to digital silence, with the streams of either encoder.

How it was measured: ESP-IDF 5.5.6, 10 ms frames, no radio. CPU is the cycle counter around the calls for all channels of a frame
of music (48 kHz) or speech (16 kHz), in % of the frame duration.

* ESP32-S3: `test_apps/bench`, and a copy of it that calls `esp_audio_codec`, on the same board with the same recordings; means. The
  outputs for the quality scores were computed in Espressif's QEMU, after 22 items had given the same bits there as on the board.
* ESP32-C6: an earlier test app, with the first half of each recording. Espressif's figure is the median frame, ours the mean
  ([docs/iram-options.md](docs/iram-options.md)).
* RAM is the total internal RAM per role: static of the library, heap per instance, one-time tables, and stack of the
  task that calls. Flash image is the code, read-only data and initialised data of the role; code placed in IRAM is stored in flash
  too, so the placement does not change it.

## Build options

| Kconfig option | default | effect |
| --- | --- | --- |
| `CONFIG_LC3_ENCODER`, `CONFIG_LC3_DECODER` | n | build the encoder / decoder API; without one, its functions are not defined and only its code leaves the image |
| `CONFIG_LC3_REFERENCE_PATHS` | n | add the float encoder and decoder of liblc3 (for tests); without it only the fast paths are built |
| `CONFIG_LC3_ENCODER_LTPF` | y | pitch analysis in the fast encoder; n saves RAM and CPU time, and costs quality at low bitrates (below) |
| `CONFIG_LC3_ENCODER_HOT_IN_IRAM` | y | per-frame encoder code (without TNS and LTPF) and arithmetic-coder tables in internal RAM, +23.4 kB (`linker.lf.in`) |
| `CONFIG_LC3_ENCODER_TNS_IN_IRAM` | as above | TNS of the encoder in internal RAM, +2.2 kB (`linker_tns.lf.in`) |
| `CONFIG_LC3_ENCODER_LTPF_IN_IRAM` | n | pitch analysis of the encoder in internal RAM, +3.4 kB; of use below 110 bytes (10 ms) or 83 bytes (7.5 ms) at 48 kHz and at lower rates (`linker_ltpf.lf.in`) |
| `CONFIG_LC3_DECODER_HOT_IN_IRAM` | n | per-frame fast decoder code in internal RAM, +12.6 kB (`linker_dec.lf.in`) |
| `CONFIG_LC3_XTENSA_SIMD` | y on the ESP32-S3, absent elsewhere | assembly kernels for Espressif's Xtensa vector instructions: same output, about 54 % off the encoder's time and 30 % off the decoder's at 48 kHz, for 7.4 kB more internal RAM and 8.1 kB more flash |

The sizes of the `IN_IRAM` options are those of the ESP32-C6.

A component that uses the codec selects what it needs (`select LC3_ENCODER`,
...). In a plain host build the macros `LC3_ENCODER` and `LC3_DECODER` default
to 1, `LC3_ENCODER_LTPF` to 1 and `LC3_REFERENCE_PATHS` to 0.

What each placement costs in time: [docs/iram-options.md](docs/iram-options.md).

`CONFIG_LC3_ENCODER_LTPF=n` saves 0.6 to 0.7 kB of state per encoder and 5.4 kB of
flash, and 0.2 kB of internal RAM for code (3.2 kB with `CONFIG_LC3_ENCODER_LTPF_IN_IRAM`). At 48 kHz from 110 bytes (10 ms) or 83
bytes (7.5 ms) per channel the stream is the same, because the postfilter of the
decoder is off there. At lower bitrates and rates the encoder takes 37 to 49 %
fewer instructions, but voiced sound is worse: up to 0.69 ODG at 8 and 16 kHz, and
the encoder no longer passes the conformance tests there
([docs/fast-encoder.md](docs/fast-encoder.md)).

Timings for 7.5 ms frames and the worst frame:
[docs/iram-options.md](docs/iram-options.md).

## Test

```
sh test/run.sh          # host gate (gcc, git): accuracy and quality of the fast paths, bit-exactness of mode 0
                        # with upstream, and test/noref.sh (build without the float paths)
python test_apps/bench/bench.py build CHIP        # ESP-IDF 5.5.6 or 6.1.1; esp32c3, esp32c6, esp32h2, esp32s3: builds, code
                                                  # placement, memory; runs nothing
python test_apps/bench/bench.py qemu CHIP         # esp32c3, esp32s3: output, instructions and memory in Espressif's QEMU
python test_apps/bench/bench.py board CHIP PORT   # output, cycles and memory on a board, which it flashes
```

The perceptual evaluation is separate: `sh test/perceptual/run.sh` (needs only docker, not part of CI), see
[test/perceptual/README.md](test/perceptual/README.md).

`sh test/conformance/run.sh ZIP` runs the LC3 conformance test software of the Bluetooth SIG, with docker and your own
copy of it (it cannot be distributed here), see [test/conformance/README.md](test/conformance/README.md).

## License

Apache-2.0. liblc3 is Copyright 2022 Google LLC; our changes are marked in the
files and listed in [NOTICE](NOTICE).
