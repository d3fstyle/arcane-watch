# Arcane Watch

Firmware for a Waveshare ESP32-S3 AMOLED watch (CO5300 + FT3168 + AXP2101), built with **PlatformIO CLI** (no IDE required).

## Requirements

- Python 3 (venv)
- PlatformIO Core (installed into the project venv)
- USB serial access to the watch

Bootstrap once:

```bash
python3 -m venv .pio-venv
.pio-venv/bin/pip install -U pip platformio
```

## Build / flash / monitor

All commands go through `./pio-env.sh` so PlatformIO stays inside the project (`.platformio-home/`, `.pio/`).

```bash
./pio-env.sh run                 # compile
./pio-env.sh run -t upload       # flash (auto-detect port)
./pio-env.sh run -t upload --upload-port /dev/ttyACM0
./pio-env.sh device monitor      # serial log (115200)
```

Board flags in `platformio.ini`: ESP32-S3, 16MB flash, OPI PSRAM, custom `partitions.csv`. Nested app sources are pulled in via `*_bridge.cpp` / `marauder_core.cpp` (same layout as the old Arduino sketch).

Legacy `arduino-cli` / `build_huge_app.sh` is obsolete for day-to-day builds; prefer PlatformIO.

## Idle / battery / BLE

After ~10 s without interaction (and with no busy app work), the watch blanks the AMOLED.

| State | Behavior |
|-------|----------|
| Apps busy (Marauder, audio, recorder, baby monitor, BLE pairing/file transfer, pending UI) | Stay awake |
| Idle + BLE advertising/connected | Panel off, **no** manual `esp_light_sleep_start()` so notifications stay reliable |
| Idle + BLE off | Manual light sleep, wake on touch INT |
| Wake display | **Double tap** (software: two IRQs within ~450 ms) or **BLE notification** / pending BLE UI |

Power helpers live in `power_mgmt.cpp`. Automatic `esp_pm` light sleep + BLE modem sleep needs a rebuilt Arduino IDF core (`custom_sdkconfig`). That path is documented in `sdkconfig.pm.example` but left disabled: on this toolchain (Python 3.14 + pioarduino HybridCompile) it currently fails with a SCons `FortranCommon` error. When enabled and working, boot should log `[PM] esp_pm_configure -> ESP_OK`.

## Touch notes

Keep FT3168 **gesture-ID mode off** while the UI is interactive; enabling it breaks normal finger reporting. Idle wake uses software double-tap only.

## UI refresh (EEZ)

See [README_UI_REFRESH.md](README_UI_REFRESH.md). After regenerating `ui/`, compile with `./pio-env.sh run`.

## What not to commit

Ignored by `.gitignore` (do not push):

- `.pio/`, `.pio-venv*/`, `.platformio-home/`
- `.dummy/`, `managed_components/`, generated `CMakeLists.txt` / `sdkconfig*`
- Build artefacts (`*.bin`, `*.elf`, …)

Keep in the repo: `platformio.ini`, `pio-env.sh`, `partitions.csv`, `sdkconfig.pm.example`, firmware sources.
