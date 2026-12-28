# AGENTS.md

ESP-IDF component: liblc3 v1.1.3 plus a fast integer encoder and decoder. Read README.md first.

## Commands

* `sh test/run.sh`: host gate (gcc, git). Must pass before every commit.
* `sh test_apps/build.sh`: esp32c6, esp32h2 and esp32s3 builds, IRAM and memory size check, needs ESP-IDF 5.5.6 or 6.1.1 in the
  environment (`. $IDF_PATH/export.sh`); CI runs it with both, each with its own size baseline. Must pass before every commit. Never flash from here.
* `sh test/qemu/run.sh`: instructions per frame, codec state, heap (tables, peak, stable use) and stack in qemu-riscv32, against
  `test/qemu/baseline.json`; in CI. Needs the ESP-IDF environment and `sh test/qemu/build_qemu.sh` once.
* `python test_apps/bench.py qemu BUILD_DIR`: the output on an ESP32-S3 in Espressif's QEMU (the Xtensa vector code)
  against the C code on the host, instructions and heap against `test_apps/bench_qemu_*.json`; in CI.
* `python test_apps/bench.py PORT BUILD_DIR`: the same on a board, with cycles, against `test_apps/bench_board_<chip>.json`;
  the only script that flashes a board, not in CI. Run it on an ESP32-S3 after a change in `xtensa/`.
* The benchmark limits are +2 % for CPU, RAM and code in internal RAM, +5 % for flash (docs/benchmarks.md). Update a
  baseline (`--update`) only for an increase that is wanted, and give the reason in the commit message.
* `sh test/perceptual/run.sh`: PEAQ / ViSQOL quality gate against the float code of liblc3 (needs only docker, about five
  minutes; test/perceptual/README.md). Run it when the output of the fast encoder or decoder changes; not in CI.
* `sh test/conformance/run.sh ZIP`: the LC3 conformance tests of the Bluetooth SIG (docker, and the user's own copy of the
  software). Run it when the output of the fast encoder changes: the margin is small. Not in CI. Never commit the software,
  its files or an image with it: the licence forbids distributing them. Do not download it without the user's consent.

## Rules

* Never commit to `main`: it mirrors upstream google/liblc3 `main`. Our work goes on `master`.
* Never reformat, rename or delete upstream files under `liblc3/`. Keep edits to them minimal and grouped (append
  code, avoid touching existing lines), so upstream merges stay small.
* A modified upstream file gets the first line `/* Modified by cataphract, 2026: <what> */` and an entry in
  NOTICE. Never remove upstream copyright headers.
* `lc3_fast_encode` 0 and `lc3_fast_decode` 0 must stay bit-exact with upstream: `test/run.sh` compares bitstream
  and PCM hashes with the pinned upstream commit.
* No float in the per-frame code of the fast encoder and decoder; the target has no FPU.
* The fast encoder's bitstream changes only on purpose: compare the streams of `test/encode_dump.c` before and after.
* If a per-frame function is renamed or split, update `linker.lf.in`, `linker_tns.lf.in` or `linker_ltpf.lf.in`
  (encoder) or `linker_dec.lf.in` (decoder) and
  check that `test_apps/build.sh` passes: a stale entry silently moves the function to flash.
* C files: public functions first, then helpers. Match the style of the file you edit; do not reformat.
* Every FreeRTOS task is created with `xTaskCreatePinnedToCore`.
* Report measured numbers (host gate output, `idf.py size-components`, board timings with the command used), never
  estimates. State what was verified on air and what was not.
* Toolchain pin: ESP-IDF 5.5.6; the builds must also pass with 6.1.1.
