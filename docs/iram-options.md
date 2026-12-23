# IRAM options: cost and gain

ESP32-C6 at 160 MHz, ESP-IDF 5.5.6, `-O2`, no float paths, no radio traffic. RAM: static internal RAM of `liblc3.a`
(`test_apps/sizes.py`). CPU: mean / worst frame of all channels, % of the frame duration, from `test_apps/h2_bench` built
for the ESP32-C6 with the first second of each recording.

| option | internal RAM | 48 kHz stereo music 120 B, 10 ms | 48 kHz stereo music 90 B, 7.5 ms | 16 kHz mono speech 40 B, 10 ms |
| --- | --- | --- | --- | --- |
| encoder in flash (`CONFIG_LC3_ENCODER_HOT_IN_IRAM=n`) | 4.0 kB | 33.2 / 48.9 % | 36.0 / 53.4 % | 14.3 / 20.1 % |
| encoder, default: LTPF in flash, the rest in internal RAM | 29.6 kB | 22.1 / 29.6 % | 23.9 / 30.6 % | 9.1 / 10.8 % |
| encoder, all in internal RAM (`CONFIG_LC3_ENCODER_LTPF_IN_IRAM=y`) | 33.0 kB | 22.2 / 29.7 % | 24.0 / 30.9 % | 9.1 / 10.7 % |
| decoder in flash (default) | 0.1 kB | 13.1 / 24.0 % | 14.0 / 21.7 % | 3.2 / 5.2 % |
| decoder in internal RAM (`CONFIG_LC3_DECODER_HOT_IN_IRAM=y`) | 12.7 kB | 13.0 / 19.2 % | 13.9 / 20.2 % | 3.2 / 4.9 % |

The worst frames contain interrupts and flash cache misses.

## Encoder placement on the ESP32-H2

Mean cycles per frame, all channels (`test_apps/h2_bench`). Internal RAM: code and tables of the encoder that the
options move there (ESP32-C6 build).

| placement | internal RAM | 48 kHz stereo music 120 B, 10 ms | 48 kHz stereo music 90 B, 7.5 ms | 16 kHz mono speech 40 B, 10 ms |
| --- | --- | --- | --- | --- |
| all in flash (`CONFIG_LC3_ENCODER_HOT_IN_IRAM=n`) | 0 | 723k | 648k | 345k |
| default: LTPF in flash, the rest in internal RAM | 25.2 kB | 354k | 287k | 150k |
| all in internal RAM (`CONFIG_LC3_ENCODER_LTPF_IN_IRAM=y`) | 28.2 kB | 355k | 288k | 145k |

With the encoder in flash the decoder is slower too, because it shares the FFT: 290k instead of 217k cycles for 48 kHz
stereo music.

Cost of moving one part to flash, relative to all in internal RAM. "Cold" empties the flash cache before every frame;
a radio stack that evicts the code several times in a frame can cost more.

| case | TNS in flash, warm / cold | LTPF in flash, warm / cold |
| --- | --- | --- |
| 48 kHz stereo music, 120 B | +1.3 / +2.9 % | -0.5 / -0.5 % |
| 48 kHz stereo music, 7.5 ms, 90 B | +1.6 / +3.6 % | -0.6 / -0.5 % |
| 48 kHz stereo speech, 100 B (LTPF active) | +1.1 / +2.2 % | +3.6 / +5.2 % |
| 16 kHz mono speech, 40 B | +1.4 / +6.2 % | +3.1 / +11.8 % |

Differences of about half a percent come from the code landing at other addresses.
