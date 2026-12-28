# AGENTS.md

ESP-IDF component: liblc3 v1.1.3 plus a fast integer encoder and decoder. Read README.md first.

## Commands

* `sh test/run.sh`: host gate (gcc, git). Must pass before every commit.
* `python test_apps/bench/bench.py build CHIP`, for each of esp32c3, esp32c6, esp32h2 and esp32s3: builds all variants and
  checks code placement and memory of the library; runs nothing. `python test_apps/bench/bench.py qemu CHIP`, for esp32c3
  and esp32s3: output, instructions per frame, heap and stack in Espressif's QEMU. They need ESP-IDF 5.5.6 or 6.1.1 in the
  environment (`. $IDF_PATH/export.sh`) and gcc; CI runs them with both, each with its own baseline. Must pass before every
  commit. Neither flashes a board.
* `python test_apps/bench/bench.py board CHIP PORT`: the output, cycles, heap and stack on a board; the only script that
  flashes one, not in CI. Run it on an ESP32-S3 after a change in `xtensa/`.
* The benchmark limits are +2 % for CPU, RAM and code in internal RAM, +5 % for flash, +8 % for the stack (docs/benchmarks.md). Update a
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
  check that `test_apps/bench/bench.py build` passes: a stale entry silently moves the function to flash.
* C files: public functions first, then helpers. Match the style of the file you edit; do not reformat.
* Every FreeRTOS task is created with `xTaskCreatePinnedToCore`.
* Report measured numbers (host gate output, `idf.py size-components`, board timings with the command used), never
  estimates. State what was verified on air and what was not.
* Toolchain pin: ESP-IDF 5.5.6; the builds must also pass with 6.1.1.
