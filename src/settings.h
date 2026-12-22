#pragma once
#include <Arduino.h>

enum PowerMode : uint8_t { POWER_NORMAL = 0, POWER_SAVER = 1 };

struct Settings {
  char ssid[33];
  char pass[65];
  char ip[16];         // fixed address, "" = DHCP
  char gateway[16];
  char mask[16];
  char apPass[9];      // setup AP password, generated on first boot
  uint8_t resolution;  // index into the table in camera.cpp
  uint8_t quality;     // JPEG 10..40, lower = better image, bigger file
  uint8_t maxFps;      // 1..25
  uint8_t powerMode;
  bool hmirror;
  bool vflip;
  bool batterySense;
};

void settingsBegin();
Settings settingsGet();                // thread-safe copy
bool settingsSave(const Settings &s);  // stores to flash
