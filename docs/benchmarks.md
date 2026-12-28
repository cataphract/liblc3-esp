# Benchmarks and their limits

`test_apps/bench` codes the recordings of `test/bench_data/`, and synthetic signals at every rate and frame duration with
lost, damaged and random frames. `test_apps/bench/bench.py` builds it, runs it and judges it, by the same steps for every chip:

    . $IDF_PATH/export.sh
    python test_apps/bench/bench.py check esp32s3
    python test_apps/bench/bench.py board esp32s3 /dev/serial/by-id/...

| figure | limit | `check`, in CI | `board` |
| --- | --- | --- | --- |
| output | that of the C code on the host | C3, S3 | yes |
| instructions per frame, mean and worst | +2 % | C3, S3 | |
| cycles per frame, mean | +2 % | | yes |
| heap, peak and stable use | +2 % | C3, S3 | yes |
| stack | +8 % | C3, S3 | yes |
| code of the library in internal RAM, its static RAM | +2 % | all chips and variants | |
| flash of the library | +5 % | all chips and variants | |
| placement of the code of every frame | as the options say | all chips and variants | |

The chips are the ESP32-C3, C6, H2 and S3. The C3 is there because Espressif's QEMU has no other RISC-V chip: its core has the
instructions of the C6 and the H2 that the codec uses. The baselines are in `test_apps/bench/baseline/`, one for each
chip and ESP-IDF version, and one for each chip that was run on a board. A figure fails when it is above its baseline by
more than the limit. `--update` writes the measured figures to the baseline.

The variants: `default`; `iram`, with all code of every frame in internal RAM; `noltpf`, without
`CONFIG_LC3_ENCODER_LTPF`; `encoder` and `decoder` alone; `float`, the float code of liblc3, for comparison on a board. QEMU
runs `default` and `noltpf`.

* QEMU counts instructions. The count repeats to the last few, but contains no flash cache misses and no pipeline stalls: a
  change of code placement or of memory accesses needs a board. QEMU does not save the vector registers of the ESP32-S3
  when tasks switch, so only a board tests that.
* The sizes are those of the codec library alone, from the linker map. Flash is the size in the image, with the code and
  data that are copied to internal RAM.
* Stereo cases count both channels.
* The stack is the most that the task used, with the registers that an interrupt saved there if one came at a deep point: up to
  192 bytes on the ESP32-S3, by chance. Its limit allows for that.
* Heap peak is the largest heap use at any moment of setup and coding. Stable use is the heap in use after two setups and
  passes over the recording, so memory that leaks counts in it. Both include the state of all channels and the tables, also
  those of the earlier cases, which stay allocated.
