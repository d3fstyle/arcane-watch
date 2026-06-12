# BLE Activation + Pairing Implementation

## Files to Modify

### 1. `ble_host.h`
```cpp
#pragma once
#include <Arduino.h>

void ble_host_init();
void ble_host_tick();
bool ble_host_is_connected();
bool ble_host_is_advertising();
void set_ble_on(bool on);

void ble_host_send_command(const char* cmd);
void ble_host_send_marauder_response(const char* data);
```

### 2. `ble_host.cpp` — Rewrite
Key changes from current version:

**Lifecycle:**
- `ble_host_init()`: Do NOT init NimBLE or create server. Just init state.
- `set_ble_on(true)`: If not initialized, call `NimBLEDevice::init()`, create server/service/chars, start advertising. Set `s_advertising = true`, record `s_advertising_start_ms`.
- `set_ble_on(false)`: Stop advertising, set `s_advertising = false`.
- Auto-off: After 5 minutes of advertising with no connection → `set_ble_on(false)`. If connected and then disconnect → restart timer.

**Pairing (SD card):**
- `#include <SD.h>`, `#include <SPI.h>`
- `const char* kPairedFilePath = "/bluetooth/paired_devices.cfg";`
- In-memory array: `char s_paired[16][18]` (max 16 MACs, format "AA:BB:CC:DD:EE:FF")
- `paired_load()`: Init SD via `SPIClass(HSPI)`, `SD.begin(SDMMC_CS, sd_spi, 25000000)`. Open file, read line by line with `file.readStringUntil('\n')`, trim, validate MAC format, store up to 16.
- `paired_save()`: Open file for write, iterate array, write each MAC + "\n".
- `paired_is_known(const char* mac)`: Linear search.
- `paired_add(const char* mac)`: If room, copy to array, call `paired_save()`.

**Server callbacks:**
- `onConnect()`: Get MAC via `connInfo.getAddress().toString()`. If paired → `s_connected = true`. If not → store `s_pending_mac`, set `s_pairing_pending = true`, DO NOT set `s_connected`.
- `onDisconnect()`: Clear `s_connected`, clear `s_pairing_pending`, restart auto-off timer.

**Tick processing:**
- `ble_host_tick()`: All existing logic PLUS:
  - Check auto-off: if advertising && !connected && (now - start_ms > 300000) → `set_ble_on(false)`
  - Check pairing: if `s_pairing_pending` and popup not shown → create LVGL msgbox "Pair with [MAC]?" with "Accept" / "Reject" buttons. Store popup state to avoid re-creating.

**New state variables:**
```cpp
bool s_advertising = false;
bool s_ble_initialized = false;
uint32_t s_advertising_start_ms = 0;
bool s_pairing_pending = false;
char s_pending_pair_mac[18];
bool s_pairing_popup_shown = false;
size_t s_paired_count = 0;
char s_paired_list[16][18];
```

### 3. `ui_bindings.h`
Add after existing action declarations:
```cpp
void action_set_ble_on(lv_event_t *e);
```

### 4. `ui_actions.cpp`
Add at the end:
```cpp
#include "ble_host.h"

extern "C" void action_set_ble_on(lv_event_t *e) {
    LV_UNUSED(e);
    set_ble_on(true);
}
```

## Implementation Order
1. Write new `ble_host.h`
2. Write new `ble_host.cpp` with all features
3. Edit `ui_bindings.h` to add `action_set_ble_on` declaration
4. Edit `ui_actions.cpp` to implement `action_set_ble_on`
5. Build test
6. Fix any compilation errors
