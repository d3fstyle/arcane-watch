#pragma once

#ifndef MARAUDER_COMPAT_EVIL_PORTAL_H
#define MARAUDER_COMPAT_EVIL_PORTAL_H

#include <Arduino.h>
#include "LinkedList.h"

#include "configs.h"

#define WAITING 0
#define GOOD 1
#define BAD 2

#define SET_HTML_CMD "sethtml="
#define SET_AP_CMD "setap="
#define RESET_CMD "reset"
#define START_CMD "start"
#define ACK_CMD "ack"
#define MAX_AP_NAME_SIZE 32
#define WIFI_SCAN_EVIL_PORTAL 30

extern char apName[MAX_AP_NAME_SIZE];
extern char index_html[MAX_HTML_SIZE];

struct ssid {
  String essid;
  uint8_t channel;
  uint8_t bssid[6];
  bool selected;
};

struct AccessPoint {
  String essid;
  uint8_t channel;
  uint8_t bssid[6];
  bool selected;
  char beacon[2];
  int8_t rssi;
  LinkedList<uint16_t>* stations;
  uint16_t packets;
  uint8_t sec;
  bool wps;
  String man;
  bool has_msg_1;
  bool has_msg_2;
  bool has_msg_3;
  bool has_msg_4;
  uint32_t last_seen_ms;
};

class EvilPortal {
public:
  int ap_index = -1;
  String target_html_name = "index.html";
  uint8_t selected_html_index = 0;
  bool using_serial_html = false;
  bool has_ap = false;
  LinkedList<String>* html_files = nullptr;

  void cleanup() {}
  String get_user_name() { return String(); }
  String get_password() { return String(); }
  bool setAP(String essid) {
    has_ap = essid.length() > 0;
    return has_ap;
  }
  void setup() {}
  bool begin(LinkedList<ssid>* ssids, LinkedList<AccessPoint>* access_points) {
    (void)ssids;
    (void)access_points;
    has_ap = false;
    return true;
  }
  void main(uint8_t scan_mode) { (void)scan_mode; }
  void setHtmlFromSerial() {}
};

#endif
