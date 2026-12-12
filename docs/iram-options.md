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
