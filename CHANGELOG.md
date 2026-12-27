# Changelog

The version is the component's own, by [semantic versioning](https://semver.org); it does not follow the version of
liblc3. Each entry names the liblc3 release it is based on.

## Unreleased

* `CONFIG_LC3_XTENSA_SIMD` (default y where it exists) runs the fast encoder and decoder on assembly kernels for Xtensa chips with
  Espressif's vector instructions (ESP32-S3), with the same output.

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
