# Benchmarks and their limits

`test_apps/bench` codes the recordings of `test/bench_data/`, and synthetic signals at every rate and frame duration with
lost, damaged and random frames. `test_apps/bench/bench.py` builds it, runs it and judges it, by the same steps for every chip:

    . $IDF_PATH/export.sh
    python test_apps/bench/bench.py build CHIP          # builds all variants; runs nothing
    python test_apps/bench/bench.py qemu CHIP           # runs in Espressif's QEMU
    python test_apps/bench/bench.py board CHIP PORT     # flashes a board and runs there

| | ESP32-C3 | ESP32-C6 | ESP32-H2 | ESP32-S3 |
| --- | --- | --- | --- | --- |
| `build`, in CI | yes | yes | yes | yes |
| `qemu`, in CI | yes | no such machine | no such machine | yes |
| `board`, by hand | yes | yes | yes | yes |

| figure | limit | `build` | `qemu` | `board` |
| --- | --- | --- | --- | --- |
| output | that of the C code on the host | | yes | yes |
| instructions per frame, mean and worst | +2 % | | yes | |
| cycles per frame, mean | +2 % | | | yes |
| heap, peak and stable use | +2 % | | yes | yes |
| stack | +8 % | | yes | yes |
| code of the library in internal RAM, its static RAM | +2 % | yes | | |
| flash of the library | +5 % | yes | | |
| placement of the code of every frame | as the options say | yes | | |

CI runs no code of the ESP32-C6 and the ESP32-H2, as QEMU has neither. The ESP32-C3 stands for them: its core has the
instructions of theirs that the codec uses, and the codec source is the same. What it cannot show: their speed, and
whatever depends on their memory layout or on their ESP-IDF configuration. Run them on a board before a release.

The baselines are in `test_apps/bench/baseline/`, one for each chip and command, and for `build` and `qemu` for each ESP-IDF
version. A figure fails when it is above its baseline by more than the limit. `--update` writes the measured figures to
the baseline.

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
