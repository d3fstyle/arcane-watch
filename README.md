# Arcane Watch

Firmware for a Waveshare ESP32-S3 AMOLED watch (CO5300 + FT3168 + AXP2101), built with **PlatformIO CLI** (no IDE required).

Includes a port of [ESP32 Marauder](https://github.com/justcallmekoko/ESP32Marauder) (Wi‑Fi / Bluetooth tooling) and two touch games adapted for the 410×502 AMOLED: **2048** and **Tetris**.

## Screenshots

Device photos of the main UI, Marauder menus, games, and apps.

### Home / menu

| Home | Main menu | Apps |
|------|-----------|------|
| ![Home screen](screenshots/00_home_screen.jpg) | ![Main menu](screenshots/01_main_menu.jpg) | ![App menu](screenshots/11_app_menu.jpg) |

### Marauder

| Menu | Wi‑Fi | AP scan | Wi‑Fi attacks |
|------|-------|---------|---------------|
| ![Marauder menu](screenshots/02_marauder_menu.jpg) | ![Wi‑Fi menu](screenshots/03_marauder_wifi_main_menu.jpg) | ![AP scan](screenshots/04_marauder_ap_scan.jpg) | ![Wi‑Fi attacks](screenshots/05_marauder_wifi_attacks_menu.jpg) |

| Bluetooth | BT attacks |
|-----------|------------|
| ![Bluetooth menu](screenshots/06_marauder_bluetooth_main_menu.jpg) | ![BT attacks](screenshots/07_marauder_bluetooth_attacks_menu.jpg) |

### Games

| Games menu | 2048 | Tetris |
|------------|------|--------|
| ![Games menu](screenshots/08_games_menu.jpg) | ![2048](screenshots/09_games_2048.jpg) | ![Tetris](screenshots/10_games_tetris.jpg) |

### Apps

| Recorder | Sound machine |
|----------|---------------|
| ![Recorder](screenshots/12_app_recorder.jpg) | ![Sound machine](screenshots/13_app_soundmachine.jpg) |

The **Baby monitor** app is a work in progress (MJPEG worked roughly; the goal is audio-only).

## Apps: Recorder & Soundmachine (SD card)

Both apps need a microSD card mounted over SPI (`SDMMC_*` pins in `pin_config.h`). They use **different folders and formats** — recordings are not auto-wired into Soundmachine.

### Recorder → `/recordings/*.wav`

1. Open **Apps → Recorder**.
2. Tap **Record** / **Stop**.
3. Each take is written as PCM WAV stereo 16‑bit @ 16 kHz:

```text
/recordings/rec001.wav
/recordings/rec002.wav
...
```

The firmware creates `/recordings` if missing and picks the next free `recNNN.wav` number. Pull the card (or copy over USB/BLE file tools if available) to get the files onto a PC.

### Soundmachine → `/soundmachine/sounds/*.mp3`

Soundmachine plays **MP3 only** (via `i2s_audio_player` + Helix MP3 decoder). Layout on the card:

```text
/soundmachine/
  sounds.config          # button → filename map
  sounds/
    whistle.mp3          # example / audio test pad
    kick.mp3
    snare.mp3
    ...
```

`sounds.config` maps pad indices `0`–`15` to filenames under `sounds/` (basename only, not a full path). Supported line forms:

```text
# comments and blank lines are ignored
button_0='kick.mp3'
button_1="snare.mp3"
button_2=hat.mp3
```

On open, the app loads that file and plays `/soundmachine/sounds/<filename>` when you tap a mapped pad. Buttons **8–15** are reserved for built-in audio tests (tones / `whistle.mp3` channel checks) and ignore the config map.

### Using a recording as a Soundmachine pad

Recorder output is **WAV**, Soundmachine input is **MP3** — convert on a PC, then install on the card:

```bash
ffmpeg -i rec001.wav -codec:a libmp3lame -qscale:a 4 kick.mp3
```

1. Copy `kick.mp3` into `/soundmachine/sounds/` on the SD card.
2. Add or edit a line in `/soundmachine/sounds.config`, e.g. `button_0='kick.mp3'`.
3. Reinsert the card and open Soundmachine (config is read when the app opens).

### WIP
It has the BLE capability to connect to a mobile app (Beeware prototype in [watchCompanion](https://github.com/d3fstyle/arcane-watch-companion). 
Is still in development and in early stage but I will put the repo public soon. It will let uploading/downloading files between the phone and the device,
find the phone with the button in device's main menu, and the baby monitor part.

## Credits / based on

| Component | Upstream | Notes |
|-----------|----------|--------|
| Marauder | [justcallmekoko/ESP32Marauder](https://github.com/justcallmekoko/ESP32Marauder) | Wi‑Fi / BLE scan & attack tooling adapted into `marauder/` for this watch UI |
| 2048 | [100askTeam/lv_lib_100ask](https://github.com/100askTeam/lv_lib_100ask) (`lv_100ask_2048`) | Game logic / palette adapted to LVGL touch gestures in `games/src/game_2048.cpp` |
| Tetris | [zamweis/t-display-s3-tetris](https://github.com/zamweis/t-display-s3-tetris) (MIT) | Piece / scoring / level speed logic ported; rendering rewritten for LVGL in `games/src/game_tetris.cpp` |

Thanks to the original authors; this firmware reuses and adapts their work for the Waveshare ESP32-S3 AMOLED watch.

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
