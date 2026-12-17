# NOVA x Bruce — hardware pin contract

This branch tracks the upstream Bruce firmware as a Git submodule at `bruce-upstream/`.

- Upstream: https://github.com/BruceDevices/firmware
- Pinned upstream commit: 2b6ba4d490bfcf94ce2574c6154537dbd5838c3d
- Upstream license: GNU AGPL-3.0; retain upstream notices and provide corresponding source when distributing binaries.

## NOVA hardware wiring (do not change)

| Component | Signal | ESP32-S3 GPIO |
|---|---|---:|
| SH1106 OLED 128x64 I2C | SDA | 8 |
| SH1106 OLED 128x64 I2C | SCL | 18 |
| User button (to GND, INPUT_PULLUP) | BTN | 38 |
| MAX98357A | BCLK | 4 |
| MAX98357A | LRC / WS | 5 |
| MAX98357A | DIN | 6 |

Board: YD ESP32-S3 N16R8 (16 MB Flash, 8 MB PSRAM).

## Important display compatibility note

The upstream Bruce tree currently has no SH1106/SSD1306 OLED board implementation in its tracked board/display paths; its generic ESP-General profile is not an SH1106 configuration. Therefore this branch preserves the wiring contract and pins the full upstream source, but does **not** claim that Bruce already boots on this OLED. The NOVA-specific SH1106 display adapter must be integrated before building a flashable Bruce-based image. Do not flash a generic Bruce ESP32-S3 build expecting this OLED to work.

This branch is intentionally separate from `main`; the existing NOVA branch remains unchanged.
