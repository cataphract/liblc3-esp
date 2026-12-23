# Changelog

## 1.1.3~2

* Fast encoder: TNS and LTPF analysis, and more precision in quiet passages. It now passes the encoder tests of the LC3
  conformance software. The streams differ from those of 1.1.3~1.
* New options `CONFIG_LC3_ENCODER_LTPF` (default y), `CONFIG_LC3_ENCODER_TNS_IN_IRAM` (follows
  `CONFIG_LC3_ENCODER_HOT_IN_IRAM`) and `CONFIG_LC3_ENCODER_LTPF_IN_IRAM` (default n).
* Faster decoder, and less RAM for the encoder and the decoder tables.
* Tests: benchmarks with limits in CI, stricter quality gate (PEAQ advanced), and a runner for the LC3 conformance
  software.

## 1.1.3~1

Initial version.
