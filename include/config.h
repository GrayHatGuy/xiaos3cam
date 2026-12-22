// Compile-time settings. Everything normally changed is in the web portal instead.
#pragma once
#include <stdint.h>

// ---- Identity / network ----
#define DEVICE_NAME "xiaos3cam"         // hostname, mDNS name (.local) and setup AP prefix
constexpr uint16_t HTTP_PORT = 80;      // page, /capture, /stream, /status, /config
constexpr uint16_t STREAM_PORT = 81;    // /stream again, where stock CameraWebServer has it

// ---- Defaults for a new board (all editable in the portal) ----
constexpr uint8_t DEFAULT_RESOLUTION = 0;  // index in camera.cpp: 0 = QVGA 320x240
constexpr uint8_t DEFAULT_QUALITY = 12;
constexpr uint8_t DEFAULT_MAX_FPS = 10;

// Largest JPEG a BambuHelper dongle accepts (CAM_MAX_JPEG in its camera_util.h).
constexpr uint32_t DONGLE_MAX_JPEG = 40960;

// ---- Timing (ms) ----
constexpr uint32_t STATUS_PERIOD_MS = 10000;      // USB status report interval
// BambuHelper refreshes every 0.3-5 s and backs off from pictures slower than 1 s,
// so the camera must not power off (and need a slow restart) between its fetches.
constexpr uint32_t CAMERA_IDLE_OFF_MS = 30000;
constexpr uint32_t BOOT_CONNECT_MS = 30000;       // no Wi-Fi after boot -> open portal
constexpr uint32_t LOST_WIFI_PORTAL_MS = 300000;  // Wi-Fi lost this long -> open portal
constexpr uint32_t RETRY_MIN_MS = 15000;          // reconnect backoff 15, 30, 60, 60... s
constexpr uint32_t RETRY_MAX_MS = 60000;

// ---- Power ----
constexpr uint32_t CPU_MHZ_ACTIVE = 160;
constexpr uint32_t CPU_MHZ_SAVER = 80;  // 80 is the minimum that keeps Wi-Fi working
constexpr uint8_t SAVER_MAX_FPS = 5;

// ---- Streaming ----
constexpr int MAX_STREAM_CLIENTS = 3;

// ---- Optional battery sensing: BAT+ --[200k]-- pin --[200k]-- GND, 100 nF pin to GND ----
#ifndef BATTERY_PIN
#define BATTERY_PIN -1  // -1 = not available on this board
#endif
constexpr float BATTERY_DIVIDER = 2.0f;
constexpr float BATTERY_CUTOFF_V = 3.30f;    // deep sleep below this
constexpr float BATTERY_RESUME_V = 3.50f;    // stay awake again above this
constexpr float BATTERY_PRESENT_V = 2.50f;   // lower = divider not fitted, ignored
constexpr uint32_t BATTERY_RECHECK_S = 900;  // wake interval while the battery is low
