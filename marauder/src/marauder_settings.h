#pragma once

#ifndef Settings_h
#define Settings_h

#include "configs.h"

#include "SPIFFS.h"
#include <FS.h>

class Settings {
  public:
    bool begin() { return SPIFFS.begin(true); }

    template <typename T>
    T loadSetting(String name) {
      (void)name;
      return T();
    }

    template <typename T>
    T saveSetting(String key, bool value) {
      (void)key;
      return static_cast<T>(value);
    }

    template <typename T>
    T saveSetting(String key, String value) {
      (void)key;
      (void)value;
      return T();
    }

    bool toggleSetting(String key) { (void)key; return true; }
    const char* getSettingType(const char* key) { (void)key; return "bool"; }
    String setting_index_to_name(int i) { (void)i; return String(); }
    int getNumberSettings() { return 0; }

    String getSettingsString() { return String(); }
    bool createDefaultSettings(fs::FS &fs, bool spec = false, uint8_t index = 0, String typeStr = "bool", String name = "") {
      (void)fs;
      (void)spec;
      (void)index;
      (void)typeStr;
      (void)name;
      return true;
    }
    void printJsonSettings(String json_string) { (void)json_string; }
};

template <>
inline bool Settings::loadSetting<bool>(String key) {
  if (key == "SavePCAP") return true;
  if (key == "EnableLED") return true;
  if (key == "ForcePMKID") return false;
  if (key == "ForceProbe") return false;
  if (key == "EPDeauth") return false;
  if (key == "ChanHop") return false;
  return false;
}

template <>
inline String Settings::loadSetting<String>(String key) {
  if (key == "ClientSSID") return String();
  if (key == "ClientPW") return String();
  return String();
}

template <>
inline uint8_t Settings::loadSetting<uint8_t>(String key) {
  return loadSetting<bool>(key) ? 1 : 0;
}

#endif
