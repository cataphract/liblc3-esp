# Xtensa vector instructions: CONFIG_LC3_XTENSA_SIMD

The option (default y where it exists) replaces the inner loops of the fast encoder and decoder by the assembly kernels of `xtensa/`. They
need Espressif's 128-bit vector extension of Xtensa (the `ee.*` instructions), which ESP-IDF declares for the ESP32-S3
only; the option appears for any Xtensa target that has it. The vector instructions of RISC-V chips such as the ESP32-P4
are different ones. The output is bit for bit that of the C code, so the quality and conformance results hold for both.

## Speed

ESP32-S3, mean cycles per frame, all channels, 240 MHz, without radio traffic (`test_apps/bench`); default placement (encoder in
internal RAM but for its LTPF, decoder in flash) and flash mode (DIO). "C" is the same code with the option off. Float is
the original liblc3 code on the FPU, in flash.

| case | float | C | kernels | against C | one core |
| --- | --- | --- | --- | --- | --- |
| encode 48 kHz stereo music, 10 ms, 120 B | 1156k | 431k | 199k | -54 % | 8.3 % |
| encode 48 kHz stereo speech, 10 ms, 120 B | 1175k | 437k | 202k | -54 % | 8.4 % |
| encode 48 kHz stereo music, 7.5 ms, 90 B | 958k | 346k | 166k | -52 % | 9.2 % |
| encode 16 kHz mono speech, 10 ms, 40 B | 415k | 176k | 69k | -61 % | 2.9 % |
| decode 48 kHz stereo music, 10 ms, 120 B | 265k | 240k | 167k | -30 % | 7.0 % |
| decode 48 kHz stereo speech, 10 ms, 100 B | 452k | 322k | 216k | -33 % | 9.0 % |
| decode 48 kHz stereo music, 7.5 ms, 90 B | 208k | 190k | 127k | -33 % | 7.1 % |
| decode 16 kHz mono speech, 10 ms, 40 B | 64k | 57k | 39k | -31 % | 1.6 % |

Code in flash moves by several percent with the addresses that the linker gives it.

With `CONFIG_LC3_ENCODER_HOT_IN_IRAM` off, 48 kHz stereo encoding takes 739k to 758k cycles at 10 ms: the kernels, too, need the
internal RAM.

## Memory

Against the C code, default options: 7.4 kB more internal RAM for code, 8.1 kB more flash, static RAM unchanged. Heap: 128 to
336 bytes more per case. Stack: 416 bytes less in the decoder, 48 to 64 less in the encoder.

## How it works

The vector unit multiplies 8- and 16-bit numbers only. The 16-bit parts (LTPF correlations and resampling, TNS
autocorrelation, MDCT window, attack detector) run on it completely. The 32-bit parts keep their products on the scalar
`MULSH` and use vectors for additions, loads, stores, comparisons and shifts, or are scheduled by hand (FFT, quantizer,
arithmetic coder, LTPF synthesis, SNS). At 8 and 24 kHz with 7.5 ms frames the MDCT runs in C.

The vector registers belong to a coprocessor that ESP-IDF saves per task. Do not call the codec from an interrupt handler.

## Tests

[benchmarks.md](benchmarks.md): in QEMU, in CI, the output of `test_apps/bench` with the kernels is compared with that of the C
code on the host. A board is needed for the cycles, and for the test in which a second task overwrites the vector registers.
Run it after a change to the kernels.

These signals run 94 % of the instructions of the assembly. Most of the others are for magnitudes that no signal here reaches,
as a peak of 31 bits after the TNS filter of the decoder.

## Source layout

| files in `xtensa/` | content |
| --- | --- |
| `xt_mdct.S`, `xt_mdct_fx.h` | MDCT, both directions: kernels, and the code around them, part of `mdct_fx.c` |
| `xt_enc_spec.*`, `xt_enc_bands.*` | encoder: spectrum; band energies, gains and SNS |
| `xt_enc_tns.*`, `xt_enc_ltpf.*`, `xt_enc_attdet.*`, `xt_enc_dot.*` | encoder: TNS; LTPF; attack detector; correlation and magnitude, for TNS and LTPF |
| `xt_dec.*`, `xt_dec_*.S` | decoder |
| `xt_asm.h`, `xt_*_asm.h` | macros; constants and structure offsets that the assembly shares with the C code, checked at compile time (`xt_offset.h`) |

Functions with external linkage start with `lc3_xt_`, static C functions with `xt_`.

The C files of `liblc3/src` call them under `#if LC3_XTENSA_SIMD`, with the C code in the `#else` branch. Three things to
know when changing the kernels:

* Many read up to 48 bytes past the end of their input. The headers say which; the buffers have the room.
* Vector additions saturate where C wraps. The value ranges given in the C code exclude both.
* Some use `a0` for data inside a loop, so a backtrace taken there is wrong.
