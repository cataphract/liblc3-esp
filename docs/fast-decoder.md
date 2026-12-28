# Fast integer decoder

The original decoder of Google's liblc3, the "float decoder" below, computes in `float`. On a chip without an FPU
(ESP32-C6) each float operation is a library call. The default decoder (`lc3_fast_decode = 1`, `include/lc3_fast.h`)
computes on integers; `lc3_fast_decode = 0` selects the float decoder, bit-exact with upstream (checked by
`test/run.sh`, built only with `CONFIG_LC3_REFERENCE_PATHS`).

## What it does

| stage | float decoder | fast decoder |
| --- | --- | --- |
| spectrum decoding, noise fill | float | int32, Q4 of the quantized units, the same values (`lc3_spec_decode_fx`) |
| global gain, SNS | `10^(g/28)`, `exp2` | log2 in Q19, `exp2` from a table (`lc3_sns_synthesize_fx`) |
| TNS | float lattice | int32 lattice (`lc3_tns_synthesize_fx`) |
| spectral shaping | float multiply | block floating point, one exponent per frame (`shape_fx` in `lc3.c`) |
| inverse MDCT | float FFT | Q31 FFT shared with the fast encoder, Q30 window, Q10 overlap (`lc3_mdct_inverse_fx`) |
| LTPF | float FIR/IIR | Q31 coefficients, Q10 samples (`lc3_ltpf_synthesize_fx`) |
| lost frames, PCM output | float | integer (`lc3_plc_synthesize_fx`, `store_*_fx`) |

Served: 7.5 and 10 ms frames, PCM rate equal to the coded rate; for anything else `lc3_setup_decoder()` returns NULL. The
fast decoder accepts and rejects the same frames as the float decoder. The integer tables of the transform are built on
the heap by the first setup of a frame duration and rate (never freed; run setups from one task). Decoders share no other
state: `lc3_decode()` calls on different decoders may run concurrently.

## Accuracy and quality

Host gate (`test/decode_accuracy.c` in `test/run.sh`): against the float decoder on the same streams, 7.5 and 10 ms, 16
to 48 kHz, with and without lost frames, the 16-bit output must have at least 70 dB SNR and differ by at most 16 LSB.
Random payloads must give the same status.

PEAQ advanced ODG and ViSQOL MOS-LQO, mean over the 22 stereo items of `test/perceptual/excerpts/`, streams of the float
encoder, 10 ms (`sh test/perceptual/run.sh test/perceptual/config-full.json`). Both decoders lose the same frames.

| rate, bytes per channel, frames lost | ODG float | ODG fast | largest item difference | MOS-LQO float | MOS-LQO fast |
| --- | --- | --- | --- | --- | --- |
| 48 kHz, 120 B, 0 % | -0.181 | -0.181 | 0.001 | 4.674 | 4.674 |
| 48 kHz, 120 B, 1 % | -0.228 | -0.228 | 0.003 | 4.666 | 4.666 |
| 48 kHz, 120 B, 5 % | -0.295 | -0.295 | 0.001 | 4.640 | 4.640 |
| 16 kHz, 40 B, 0 % | -1.465 | -1.465 | 0.003 | 4.636 | 4.636 |
| 16 kHz, 40 B, 1 % | -1.813 | -1.813 | 0.004 | 4.627 | 4.627 |
| 16 kHz, 40 B, 5 % | -1.934 | -1.935 | 0.010 | 4.599 | 4.599 |

The rows compare the two decoders, not the loss rates: PEAQ scores the two speech items at 16 kHz better with losses.

## CPU

Mean cycles per frame, all channels (`test_apps/bench`, default placement: in flash, except the FFT that the encoder
keeps in internal RAM; on the C6 the first half of each stream), and instructions per frame of the emulated
ESP32-C3 ([benchmarks.md](benchmarks.md)):

| case | C6 cycles | H2 cycles | instructions, mean | worst |
| --- | --- | --- | --- | --- |
| 48 kHz stereo music, 10 ms, 120 B | 209k | 217k | 179k | 249k |
| 48 kHz stereo speech, 10 ms, 100 B (LTPF active) | 301k | 312k | 252k | 428k |
| 48 kHz stereo music, 7.5 ms, 90 B | 168k | 175k | 143k | 198k |
| 16 kHz mono speech, 10 ms, 40 B | 52k | 57k | 44k | 66k |

Share of the instructions, 48 kHz stereo:

| stage | music, 120 B | speech, 100 B |
| --- | --- | --- |
| inverse MDCT | 39 % | 28 % |
| spectrum decoding, side data | 31 % | 19 % |
| SNS, spectral shaping | 20 % | 15 % |
| PCM output | 5 % | 3 % |
| TNS | 2 % | 5 % |
| LTPF | under 1 % | 28 % |

Against the float decoder on the C6 (160 MHz, generated signals, time per frame):

| case | float decoder | fast decoder |
| --- | --- | --- |
| 16 kHz mono, 40 B | 4.3 ms | 0.43 ms |
| 48 kHz stereo, 120 B | 16.6 ms, not real time | 1.3 ms |
| 48 kHz stereo, 100 B, LTPF on every frame | 40.4 ms, not real time | 2.7 ms |

`CONFIG_LC3_DECODER_HOT_IN_IRAM`: [iram-options.md](iram-options.md). `idf.py flash` of a test app also writes its own
bootloader and partition table; on a board that keeps other data, write only the app image.
