# Xtensa vector instructions: CONFIG_LC3_XTENSA_SIMD

The option (default y where it exists) replaces the inner loops of the fast encoder and decoder by the assembly kernels of `xtensa/`. They
need Espressif's 128-bit vector extension of Xtensa (the `ee.*` instructions), which ESP-IDF declares for the ESP32-S3
only; the option appears for any Xtensa target that has it. The vector instructions of RISC-V chips such as the ESP32-P4
are different ones. The output is bit for bit that of the C code, so the quality and conformance results hold for both.

## Speed

ESP32-S3, cycles per frame, all channels, 240 MHz, without radio traffic; default placement (encoder in internal RAM but for its
LTPF, decoder in flash). "C" is the same code with the option off and every per-frame encoder function in internal RAM.
Float is the original liblc3 code on the FPU.

| case | float | C | kernels | against C | one core |
| --- | --- | --- | --- | --- | --- |
| encode 48 kHz stereo music, 10 ms, 120 B | 1069k | 430k | 197k | -54 % | 8.2 % |
| encode 48 kHz stereo speech, 10 ms, 120 B | 1084k | 435k | 200k | -54 % | 8.4 % |
| encode 48 kHz stereo music, 7.5 ms, 90 B | 882k | 344k | 164k | -52 % | 9.1 % |
| encode 16 kHz mono speech, 10 ms, 40 B | 375k | 178k | 69k | -61 % | 2.9 % |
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

`test_apps/xtensa_simd` runs on the board. It compares the kernels with the C code on random and extreme input, and
runs the whole codec at all rates while another task overwrites the vector registers. `test_apps/xtensa_simd/host_codec.sh` prints
the hashes that its `CODEC` lines must show, from the C code on a PC. `test_apps/build.sh` builds the app and checks its size.

`test_apps/xtensa_simd/run_qemu.sh` runs the same app in Espressif's QEMU, as CI does, and compares the hashes. It proves
the output only: QEMU does not model the cycles, and does not save the vector registers when tasks switch, so it leaves out
the task that overwrites them. After a change to the kernels, run the app on a board for both.

## Source layout

| files in `xtensa/` | content |
| --- | --- |
| `xt_mdct.S`, `xt_mdct_fx.h` | MDCT, both directions: kernels, and the code around them, part of `mdct_fx.c` |
| `xt_enc_spec.*`, `xt_enc_bands.*`, `xt_enc_tns_ltpf.*` | encoder: spectrum; band energies and SNS; TNS, LTPF and attack detector |
| `xt_dec.*`, `xt_dec_*.S` | decoder |
| `xt_asm.h`, `xt_*_asm.h` | function macros; structure offsets, checked at compile time |

The C files of `liblc3/src` call them under `#if LC3_XTENSA_SIMD`, with the C code in the `#else` branch. Three things to
know when changing the kernels:

* Many read up to 48 bytes past the end of their input. The headers say which; the buffers have the room.
* Vector additions saturate where C wraps. The value ranges given in the C code exclude both.
* Some use `a0` for data inside a loop, so a backtrace taken there is wrong.
