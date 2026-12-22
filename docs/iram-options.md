# IRAM options: cost and gain

ESP32-C6 at 160 MHz, ESP-IDF 5.5.6, `-O2`, no reference paths. RAM: static internal RAM of `liblc3.a`
(`esp_idf_size --archives`). CPU: median frame / worst steady frame over music, speech, castanets, a sweep and noise,
% of the frame duration.

| option | internal RAM | 48 kHz stereo 120 B, 10 ms | 16 kHz mono 40 B, 10 ms | 48 kHz stereo 90 B, 7.5 ms | 16 kHz mono 30 B, 7.5 ms |
| --- | --- | --- | --- | --- | --- |
| encoder code in flash | 7.4 kB | 31.8 / 35.2 % | 7.2 / 8.1 % | 34.5 / 39.4 % | 8.9 / 10.1 % |
| encoder code in IRAM (default) | +26.0 kB | 24.3 / 28.5 % | 5.9 / 6.2 % | 27.0 / 31.0 % | 6.9 / 7.3 % |
| decoder code in flash (default) | | 14.9 / 15.7 % | 3.0 / 3.2 % | 16.3 / 17.0 % | 3.5 / 4.0 % |
| decoder code in IRAM | +10.9 kB | 14.9 / 15.8 % | 3.0 / 3.2 % | 16.4 / 17.1 % | 3.5 / 3.6 % |

The table was measured on an encoder without TNS and LTPF. The figures below are those of the current encoder, on an
ESP32-H2 at 96 MHz without radio traffic.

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
