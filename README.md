# liblc3-esp

[liblc3](https://github.com/google/liblc3) (LC3 / LC3 Plus codec, Apache-2.0) as an ESP-IDF component, with a fast
integer encoder and decoder for chips without an FPU. Verified on the ESP32-C6 only; other chips are untested.
The upstream tree is under `liblc3/` (base v1.1.3, `96a3af0`); our changes are listed in [NOTICE](NOTICE).

## Use

Add the component with the ESP Component Manager; `--git-ref` is a tag or a full commit hash of this repository:

```sh
idf.py add-dependency --git https://github.com/cataphract/liblc3-esp.git --git-ref <tag or commit> lc3
```

This writes the dependency to `main/idf_component.yml` (`--path` selects another component); written by hand:

```yaml
dependencies:
  lc3:
    git: https://github.com/cataphract/liblc3-esp.git
    version: <tag or commit>
```

The component that calls the codec lists `lc3` in its `REQUIRES` (or `PRIV_REQUIRES`):

```cmake
idf_component_register(SRCS "main.c" REQUIRES lc3)
```

Enable `CONFIG_LC3_ENCODER` and/or `CONFIG_LC3_DECODER` and use the API of `lc3.h`. The fast encoder and decoder
are the default; the two switches of `include/lc3_fast.h`, read at setup, select the reference code instead. The setup
calls return NULL for a configuration the selected path does not serve; there is no fallback.

| switch | 1 (default) | 0 |
| --- | --- | --- |
| `lc3_fast_encode` | integer encoder: 7.5 and 10 ms frames, 8 to 48 kHz, PCM rate equal to or above the coded rate; no LTPF, no TNS | upstream encoder, bit-exact; needs `CONFIG_LC3_REFERENCE_PATHS` |
| `lc3_fast_decode` | integer decoder: 7.5 and 10 ms frames, PCM rate equal to the coded rate | upstream decoder, bit-exact; needs `CONFIG_LC3_REFERENCE_PATHS` |

Encoders share static scratch: `lc3_encode()` calls must not run concurrently. Decoders share no per-frame state.

What the fast paths trade (host, 22 items of 20 s of EBU SQAM and Creative Commons music, PEAQ basic ODG from GstPEAQ):

* Encoder, streams decoded by the reference decoder: 48 kHz, 120 bytes per channel, 10 ms: ODG -0.222 for both
  encoders (worst item 0.17 lower); 7.5 ms, 90 bytes: -0.259 against -0.269. The streams carry no LTPF and no TNS.
* Decoder: 16-bit output within 74.3 to 92.2 dB SNR of the reference decoder (max deviation 6 LSB), ODG within 0.013.

Details and measurement methods: [docs/fast-encoder.md](docs/fast-encoder.md), [docs/fast-decoder.md](docs/fast-decoder.md).

Against Espressif's binary-only `esp_audio_codec` 2.7.0 (details in [docs/esp-audio-codec.md](docs/esp-audio-codec.md)):
same encoder quality, about 6 times fewer encoder cycles and half the decoder cycles, a decoder without its
full-scale errors, but more RAM. Total internal RAM per role (static of the library + heap per instance + one-time
tables + stack in the call), ESP32-C6, 10 ms frames, measured with heap counters and wrapped allocators:

| | 48 kHz stereo 120 B, encoder / decoder | 16 kHz mono 40 B, encoder / decoder |
| --- | --- | --- |
| liblc3-esp, default IRAM options | 54.8 / 32.6 kB | 41.7 / 10.5 kB |
| liblc3-esp, encoder code in flash | 28.8 kB | 15.7 kB |
| esp_audio_codec 2.7.0 | 12.7 / 15.2 kB | 6.8 / 7.1 kB |

## Build options

| Kconfig option | default | effect |
| --- | --- | --- |
| `CONFIG_LC3_ENCODER`, `CONFIG_LC3_DECODER` | n | build the encoder / decoder API; without one, its functions are not defined and only its code leaves the image |
| `CONFIG_LC3_REFERENCE_PATHS` | n | add the float reference encoder and decoder (for tests); without it only the fast paths are built |
| `CONFIG_LC3_ENCODER_HOT_IN_IRAM` | y | per-frame encoder code and arithmetic-coder tables in internal RAM (`linker.lf.in`) |
| `CONFIG_LC3_DECODER_HOT_IN_IRAM` | n | per-frame fast decoder code in internal RAM (`linker_dec.lf.in`) |

A component that uses the codec selects what it needs (`select LC3_ENCODER`, ...). In a plain host build the macros
`LC3_ENCODER` and `LC3_DECODER` default to 1 and `LC3_REFERENCE_PATHS` to 0.

IRAM options on the ESP32-C6 (160 MHz, ESP-IDF 5.5.6, `-O2`, no reference paths). RAM: static internal RAM of
`liblc3.a` (`esp_idf_size --archives`). CPU: cycle counter around the calls for all channels of a frame, interrupts
off, no radio; median frame of music (48 kHz) or speech (16 kHz) over 5 rounds / worst steady frame over music,
speech, castanets, a sweep and noise; % of the frame duration.

| option | internal RAM | 48 kHz stereo 120 B, 10 ms | 16 kHz mono 40 B, 10 ms | 48 kHz stereo 90 B, 7.5 ms | 16 kHz mono 30 B, 7.5 ms |
| --- | --- | --- | --- | --- | --- |
| encoder code in flash | 7.4 kB | 31.8 / 35.2 % | 7.2 / 8.1 % | 34.5 / 39.4 % | 8.9 / 10.1 % |
| encoder code in IRAM (default) | +26.0 kB | 24.3 / 28.5 % | 5.9 / 6.2 % | 27.0 / 31.0 % | 6.9 / 7.3 % |
| decoder code in flash (default) | | 14.9 / 15.7 % | 3.0 / 3.2 % | 16.3 / 17.0 % | 3.5 / 4.0 % |
| decoder code in IRAM | +10.9 kB | 14.9 / 15.8 % | 3.0 / 3.2 % | 16.4 / 17.1 % | 3.5 / 3.6 % |

Choose by what is short. If the CPU budget is tight (48 kHz stereo next to Bluetooth), keep the encoder option on:
it saves about a quarter of the encoder time for 26 kB of internal RAM. Turn it off when internal RAM is short and
the encoder has headroom. The decoder option changes the decoder time by less than 0.4 % of the frame without radio
load; enable it only when internal RAM is plentiful (under radio load the flash cache misses more, not measured).

## Test

```
sh test/run.sh          # host gate (gcc, git): accuracy and quality of the fast paths, bit-exactness of mode 0
                        # with upstream, and test/noref.sh (build without the reference paths)
sh test_apps/build.sh   # ESP-IDF 5.5.6: esp32c6 builds of test_apps/c6_encode and c6_decode, IRAM placement check
```

## License

Apache-2.0. liblc3 is Copyright 2022 Google LLC; our changes are marked in the files and listed in [NOTICE](NOTICE).
