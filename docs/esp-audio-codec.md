# Comparison with Espressif's esp_audio_codec

Espressif's `esp_audio_codec` component (version 2.7.0) contains a fixed-point LC3 encoder and decoder built for the
ESP32-C6. It is distributed as a binary (`libesp_audio_codec.a`) under the Espressif Modified MIT licence (Espressif
products only). Linked next to liblc3, four global symbols clash (`lc3_fft_twiddles_bf2`, `lc3_fft_twiddles_bf3`,
`lc3_mdct_rot`, `lc3_mdct_win`).

Quality, host, 22 items of 20 s (EBU SQAM and Creative Commons music), 48 kHz stereo, 120 bytes per channel, 10 ms,
PEAQ basic ODG from GstPEAQ:

| | esp_audio_codec 2.7.0 | liblc3-esp, `lc3_fast_encode` 1 / `lc3_fast_decode` 1 |
| --- | --- | --- |
| Encoder, streams decoded by the reference decoder | ODG -0.225 (reference encoder -0.222) | ODG -0.222 |
| Decoder, streams of the reference encoder | full-scale errors on 3 of 22 items (organ from frame 1666 to the end of channel 0, double bass 9 frames, harpsichord 2 frames), also with its own streams; the other 19 items within 64 to 74 dB SNR of the reference decoder | all 22 items within 74.3 to 92.2 dB SNR of the reference decoder |

CPU, ESP32-C6 at 160 MHz, ESP-IDF 5.5.6, cycle counter around each call with interrupts off, no radio, 48 kHz
stereo 120 bytes per channel or 16 kHz mono 40 bytes, 10 ms frames, music or speech excerpt; median frame in % of
the frame duration. liblc3-esp with the default IRAM options (encoder in IRAM, decoder in flash), Espressif's library
in flash.

| | esp_audio_codec 2.7.0 | liblc3-esp |
| --- | --- | --- |
| Encoder, 48 kHz stereo, music | 143 % (not real time) | 24.2 % |
| Encoder, 16 kHz mono, speech | 41.6 % | 5.9 % |
| Decoder, 48 kHz stereo, music | 30.3 % | 15.0 % |
| Decoder, 16 kHz mono, speech | 4.9 % | 3.1 % |

Both encoders give the same streams on the board as on the host (equal stream checksums).

## RAM

Measured on the ESP32-C6 with ESP-IDF 5.5.6 (`-O2`):

* Static: `.data`, `.bss` and IRAM code of the library archive from `esp_idf_size --archives`, in an image that calls
  only the encoder or only the decoder API.
* Heap: an app that links both libraries with `malloc`, `calloc`, `realloc`, `free`, `heap_caps_*`, `memalign`,
  `aligned_alloc` and `posix_memalign` wrapped (`-Wl,--wrap`) logs every call with size, capabilities and caller
  during setup, 1000 frames (first frame included, every 37th decoder frame lost) and close; internal free heap
  (`heap_caps_get_free_size(MALLOC_CAP_INTERNAL)`) before and after each step. Per instance = the free heap taken by
  a second setup (allocator overhead included); one-time = what close does not return. Two boots, one with the
  decoders first and one with the encoders first, so that each sees its one-time allocations alone.
* Stack: high-water mark of a task that runs only the setup, and of one that runs only the 1000 frames, minus the
  168 bytes the measuring task uses itself; no printf in the window.

What the heap log shows:

* esp_audio_codec allocates every buffer with `calloc` (default capabilities: internal RAM on the C6) through
  `media_lib_module_calloc`: 31 to 43 blocks per instance, the largest 1,920 B (encoder) and 3,840 B (decoder,
  48 kHz). It builds no shared tables, frees everything at close, and allocates nothing during encode or decode.
* liblc3-esp: the caller allocates one block per channel (`lc3_encoder_size()`, `lc3_decoder_size()`; it may also be
  static). The first setup of a frame duration and rate builds the integer transform tables (8 to 12 `malloc` /
  `calloc` blocks), shared by every encoder and decoder of that duration and rate and never freed; the decoder adds a
  window of 0.9 to 3.1 kB once. Nothing is allocated during encode or decode.

| 10 ms unless noted | static | heap per instance | one-time | stack setup / frames | total |
| --- | --- | --- | --- | --- | --- |
| **Encoder, 48 kHz stereo 120 B** | | | | | |
| liblc3-esp, code in IRAM (default) | 33,433 | 10,816 (2 blocks of 5,404) | 7,460 | 980 / 3,120 | 54,829 |
| liblc3-esp, code in flash | 7,437 | 10,816 | 7,460 | 980 / 3,120 | 28,833 |
| esp_audio_codec | 328 | 11,120 (43 blocks, largest 1,920) | 0 | 432 / 1,264 | 12,712 |
| **Encoder, 48 kHz mono 120 B** | | | | | |
| liblc3-esp, IRAM / flash | 33,433 / 7,437 | 5,408 | 7,460 | 3,120 | 49,421 / 23,425 |
| esp_audio_codec | 328 | 8,912 (32 blocks) | 0 | 1,264 | 10,504 |
| **Encoder, 16 kHz mono 40 B** | | | | | |
| liblc3-esp, IRAM / flash | 33,433 / 7,437 | 2,608 | 2,496 | 3,120 | 41,657 / 15,661 |
| esp_audio_codec | 328 | 5,236 (31 blocks) | 0 | 1,264 | 6,828 |
| **Encoder, 7.5 ms, 48 kHz stereo 90 B / 16 kHz mono 30 B** | | | | | |
| liblc3-esp, IRAM | 33,433 | 9,184 / 2,336 | 5,964 / 1,992 | 3,120 | 51,701 / 40,881 |
| esp_audio_codec | 328 | 9,792 / 4,968 | 0 | 1,264 | 11,384 / 6,560 |
| **Decoder, 48 kHz stereo 120 B** | | | | | |
| liblc3-esp, code in flash (default) | 520 | 18,176 (2 blocks of 9,084) | 10,584 (3,124 with an encoder at the same rate) | 752 / 3,296 | 32,576 |
| liblc3-esp, code in IRAM | 11,434 | 18,176 | 10,584 | 752 / 3,296 | 43,490 |
| esp_audio_codec | 604 | 13,596 (32 blocks, largest 3,840) | 0 | 448 / 960 | 15,160 |
| **Decoder, 48 kHz mono 120 B** | | | | | |
| liblc3-esp, flash | 520 | 9,088 | 10,584 | 3,296 | 23,488 |
| esp_audio_codec | 604 | 10,292 (23 blocks) | 0 | 928 | 11,824 |
| **Decoder, 16 kHz mono 40 B** | | | | | |
| liblc3-esp, flash | 520 | 3,168 | 3,540 (1,044 with an encoder) | 3,296 | 10,524 |
| esp_audio_codec | 604 | 5,536 (25 blocks, largest 1,788) | 0 | 912 | 7,052 |
| **Decoder, 7.5 ms, 48 kHz stereo 90 B / 16 kHz mono 30 B** | | | | | |
| liblc3-esp, flash | 520 | 17,024 / 2,976 | 8,512 / 2,844 | 3,296 | 29,352 / 9,636 |
| esp_audio_codec | 604 | 10,792 / 4,944 | 0 | 960 | 12,356 / 6,508 |

Bytes; total = static + heap per instance + one-time + stack of the frames. In total internal RAM esp_audio_codec is
lower in every configuration: by 42 kB (encoder, 48 kHz stereo, our default IRAM placement), 16 kB with our encoder
code in flash, and 17 kB (decoder). Our static RAM is mostly the IRAM placement, which buys the encoder time above;
the rest is the per-channel state, the shared transform tables and a deeper stack. With several instances at the same
rate the one-time tables are paid once. Its heap use is split into many small blocks (largest 3.8 kB); ours is one
block per channel of up to 9.1 kB, which the caller may allocate statically.

## Flash image

Size of the code and constant data one role pulls in, linked from the objects with `--gc-sections`, no libc, ESP32-C6
(`rv32imac`), the toolchain of ESP-IDF 5.5.6 (riscv32-esp-elf-gcc 14.2.0). esp_audio_codec: `lib/esp32c6/libesp_audio_codec.a`
of the 2.7.0 package from the ESP Component Registry, roots `esp_lc3_enc_*` or `esp_lc3_dec_*`, unresolved symbols
ignored. liblc3-esp: the sources of `CMakeLists.txt` compiled with the component's options (`-O2 -ffunction-sections
-fdata-sections -DLC3_REFERENCE_PATHS=0`, `LC3_ENCODER=1 LC3_DECODER=0` or the reverse), roots `lc3_encode`,
`lc3_setup_encoder`, `lc3_encoder_size` or the decoder equivalents. Bytes of `.text`, `.rodata` and the initialised
`.data` / `.sdata` (not `.bss`):

| | .text | .rodata | .data + .sdata | total |
| --- | --- | --- | --- | --- |
| Encoder, esp_audio_codec | 50,978 | 48,996 | 664 | 100,638 |
| Encoder, liblc3-esp | 22,488 | 47,972 | 792 | 71,252 |
| Decoder, esp_audio_codec | 36,816 | 44,374 | 816 | 82,006 |
| Decoder, liblc3-esp | 20,146 | 46,102 | 636 | 66,884 |

The sums are of object files, not of a linked image: no section alignment, no ESP-IDF startup code. Code that the
IRAM options place in internal RAM is stored in the flash image all the same, so these totals hold for both
placements. Tables shared by the encoder and the decoder are counted in each role.
