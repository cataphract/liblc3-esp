# ESP32-S3: CONFIG_LC3_S3_VECTOR

The option (default n) replaces the inner loops of the fast encoder and decoder by the kernels of `s3/`, written for the
ESP32-S3. The output is bit for bit that of the C code, so the quality and conformance results hold for both.

## Speed

Cycles per frame, all channels, 240 MHz, without radio traffic; default placement (encoder in internal RAM but for its
LTPF, decoder in flash). "C" is the same code with the option off and every per-frame encoder function in internal RAM.
Float is the original liblc3 code on the FPU.

| case | float | C | S3 kernels | against C | one core |
| --- | --- | --- | --- | --- | --- |
| encode 48 kHz stereo music, 10 ms, 120 B | 1069k | 430k | 196k | -54 % | 8.2 % |
| encode 48 kHz stereo speech, 10 ms, 120 B | 1084k | 435k | 200k | -54 % | 8.3 % |
| encode 48 kHz stereo music, 7.5 ms, 90 B | 882k | 344k | 164k | -52 % | 9.1 % |
| encode 16 kHz mono speech, 10 ms, 40 B | 375k | 178k | 68k | -61 % | 2.9 % |
| decode 48 kHz stereo music, 10 ms, 120 B | 275k | 239k | 164k | -32 % | 6.8 % |
| decode 48 kHz stereo speech, 10 ms, 100 B | 464k | 322k | 214k | -34 % | 8.9 % |
| decode 48 kHz stereo music, 7.5 ms, 90 B | 217k | 189k | 123k | -35 % | 6.8 % |
| decode 16 kHz mono speech, 10 ms, 40 B | 66k | 56k | 38k | -34 % | 1.6 % |

The decoder runs from flash, so its figures move by several percent with the addresses the linker gives the code.

With `CONFIG_LC3_ENCODER_HOT_IN_IRAM` off, 48 kHz stereo encoding takes 480k to 495k cycles at 10 ms: the kernels, too, need the
internal RAM.

## Memory

Against the C code, default options: 7.6 kB more internal RAM for code, 8.4 kB more flash, static RAM unchanged. Heap: 128 to
336 bytes more per case. Stack: 416 bytes less in the decoder, 48 to 64 less in the encoder.

## How it works

The vector unit multiplies 8- and 16-bit numbers only. The 16-bit parts (LTPF correlations and resampling, TNS
autocorrelation, MDCT window, attack detector) run on it completely. The 32-bit parts keep their products on the scalar
`MULSH` and use vectors for additions, loads, stores, comparisons and shifts, or are scheduled by hand (FFT, quantizer,
arithmetic coder, LTPF synthesis, SNS). At 8 and 24 kHz with 7.5 ms frames the MDCT runs in C.

The vector registers belong to a coprocessor that ESP-IDF saves per task. Do not call the codec from an interrupt handler.

## Tests

`test_apps/s3_vector` runs on the board. It compares the kernels with the C code on random and extreme input, and
runs the whole codec at all rates while another task overwrites the vector registers. `test_apps/s3_vector/host_codec.sh` prints
the hashes that its `CODEC` lines must show, from the C code on a PC. `test_apps/build.sh` builds the app and checks its size.
