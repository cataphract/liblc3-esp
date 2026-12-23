# Benchmarks and their limits

Three benchmarks run the fast encoder and decoder on the recordings of `test/bench_data/` and compare the figures with
a committed baseline (`test/bench_check.py`). They fail when a figure is above its baseline by more than the limit:

| figure | limit | measured by | baseline | in CI |
| --- | --- | --- | --- | --- |
| instructions per frame, mean and worst frame | +2 % | `test/qemu/run.sh` | `test/qemu/baseline.json` | job `bench` |
| codec state, stack, heap: tables, peak, stable use | +2 % | `test/qemu/run.sh` | `test/qemu/baseline.json` | job `bench` |
| code in internal RAM, static RAM | +2 % | `test_apps/build.sh` | `test_apps/sizes_baseline_idf<version>.json` | job `esp32c6`, ESP-IDF 5.5.6 and 6.1.1 |
| flash | +5 % | `test_apps/build.sh` | `test_apps/sizes_baseline_idf<version>.json` | job `esp32c6`, ESP-IDF 5.5.6 and 6.1.1 |
| cycles per frame, mean; stack, heap peak and stable use | +2 % | `test_apps/bench_board.py` | `test_apps/bench_board_h2.json` | no, needs an ESP32-H2 |

* CI has no board, so it judges CPU time by the instructions that qemu-riscv32 executes for code built with the compiler
  and flags of the ESP32-C6. The count is the same on every run. It does not contain flash cache misses and pipeline
  stalls: a change of code placement or of memory accesses needs the board benchmark.
* The sizes are those of the codec library alone, from the linker maps of `c6_encode` (encoder only) and `h2_bench`
  (encoder and decoder; `h2_bench_iram` with all per-frame code in internal
  RAM: `CONFIG_LC3_DECODER_HOT_IN_IRAM` and `CONFIG_LC3_ENCODER_LTPF_IN_IRAM`). Flash is the size in the image, with
  the code and data that are copied to internal RAM.
* The `_noltpf` cases are the encoder without `CONFIG_LC3_ENCODER_LTPF`.
* Stereo cases count both channels. State is per channel.
* Heap peak is the largest heap use at any moment of setup and coding. Stable use is the heap in use at the end, after
  all frames and a new setup of the same configuration, so memory that leaks counts in it. Both include the state of all
  channels and the tables; on the board also the tables of the earlier cases, which stay allocated.
* An output hash that differs from the baseline is reported but is no failure.

`--update` on any of the three commands writes the measured figures to the baseline.

    . $IDF_PATH/export.sh
    sh test/qemu/build_qemu.sh          # once; needs libglib2.0-dev, ninja, flex, bison
    sh test/qemu/run.sh
    sh test_apps/build.sh
    python test_apps/bench_board.py /dev/serial/by-id/... test_apps/h2_bench/build
