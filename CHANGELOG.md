# Changelog

The version is the component's own, by [semantic versioning](https://semver.org); it does not follow the version of
liblc3. Each entry names the liblc3 release it is based on.

## 2.1.0

Based on liblc3 v1.1.3.

* ESP32-S3: the fast encoder and decoder run on assembly kernels for Espressif's Xtensa vector instructions, with the same
  output. At 48 kHz stereo the encoder needs about 54 % fewer cycles and the decoder about 30 % fewer. The new option
  `CONFIG_LC3_XTENSA_SIMD` is on by default where the chip has the instructions; it takes 7.4 kB more internal RAM and
  8.1 kB more flash. With it, do not call the codec from an interrupt handler.
* The ESP32-S3 is a verified chip.
* Tests: one benchmark app and script for the ESP32-C3, C6, H2 and S3, `test_apps/bench`, which runs in Espressif's QEMU in CI.

## 2.0.0

Based on liblc3 v1.1.3.

* Fast encoder: TNS and LTPF analysis, and more precision in quiet passages. It now passes the encoder tests of the LC3
  conformance software. The streams differ from those of 1.1.3~1.
* New options `CONFIG_LC3_ENCODER_LTPF` (default y), `CONFIG_LC3_ENCODER_TNS_IN_IRAM` (follows
  `CONFIG_LC3_ENCODER_HOT_IN_IRAM`) and `CONFIG_LC3_ENCODER_LTPF_IN_IRAM` (default n).
* Faster decoder, and less RAM for the encoder and the decoder tables.
* CI also builds with ESP-IDF 6.1.
* Tests: benchmarks with limits in CI, stricter quality gate (PEAQ advanced), and a runner for the LC3 conformance
  software.

## 1.1.3~1

Initial version, based on liblc3 v1.1.3.
