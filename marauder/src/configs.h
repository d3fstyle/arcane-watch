#pragma once

#ifndef MARAUDER_COMPAT_CONFIGS_H
#define MARAUDER_COMPAT_CONFIGS_H

#define GENERIC_ESP32
#define HAS_BT
#define HAS_NIMBLE_2
#define HAS_IDF_3

#define JSON_SETTING_SIZE 2048
#define MARAUDER_VERSION "compat"
#define GRAPH_REFRESH 100
#define TRACK_EVICT_SEC 90
#define DUAL_BAND_CHANNELS 51
#define BANNER_TIME GRAPH_REFRESH
#define HOP_DELAY 1000

#define MODE_ATTACK 1
#define MODE_SNIFF 2
#define MODE_OFF 3

#define HARDWARE_NAME "Arcane Watch"

#define TFT_BLACK 0
#define TFT_WHITE 0
#define TFT_CYAN 0
#define TFT_BLUE 0
#define TFT_RED 0
#define TFT_GREEN 0
#define TFT_GREY 0
#define TFT_GRAY 0
#define TFT_MAGENTA 0
#define TFT_VIOLET 0
#define TFT_ORANGE 0
#define TFT_YELLOW 0
#define STANDARD_FONT_CHAR_LIMIT 40
#define FLASH_BUTTON -1
#define CHAN_PER_PAGE 7

#define MEM_LOWER_LIM 10000
#define MAX_HTML_SIZE 11400
#define mac_history_len 100
#define mac_history_len_half (mac_history_len / 2)
#define BUF_SIZE (3 * 1024)
#define SNAP_LEN 2324

#include <FS.h>
#include <functional>
#include "LinkedList.h"
#include <SPIFFS.h>

#endif
