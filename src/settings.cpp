#include "settings.h"
#include <Preferences.h>
#include "camera.h"
#include "config.h"

static Preferences prefs;
static Settings current;
static SemaphoreHandle_t mux;

static void loadString(const char *key, char *dst, size_t size) {
  if (prefs.isKey(key)) prefs.getString(key, dst, size);
}

void settingsBegin() {
  mux = xSemaphoreCreateMutex();
  memset(&current, 0, sizeof(current));
  if (!prefs.begin("xiaos3cam", false)) Serial.println("[cfg] ERROR: flash settings unavailable");
  loadString("ssid", current.ssid, sizeof(current.ssid));
  loadString("pass", current.pass, sizeof(current.pass));
  loadString("ip", current.ip, sizeof(current.ip));
  loadString("gw", current.gateway, sizeof(current.gateway));
  loadString("mask", current.mask, sizeof(current.mask));
  loadString("appass", current.apPass, sizeof(current.apPass));
  current.resolution = prefs.getUChar("res", DEFAULT_RESOLUTION);
  if (current.resolution >= camResolutionCount()) current.resolution = DEFAULT_RESOLUTION;
  current.quality = constrain(prefs.getUChar("quality", DEFAULT_QUALITY), 10, 40);
  current.maxFps = constrain(prefs.getUChar("fps", DEFAULT_MAX_FPS), 1, 25);
  current.powerMode = prefs.getUChar("power", POWER_NORMAL) == POWER_SAVER ? POWER_SAVER : POWER_NORMAL;
  current.hmirror = prefs.getBool("hmirror", false);
  current.vflip = prefs.getBool("vflip", false);
  current.batterySense = BATTERY_PIN >= 0 && prefs.getBool("batt", false);

  if (strlen(current.apPass) != 8) {
    snprintf(current.apPass, sizeof(current.apPass), "%08u", (unsigned)(esp_random() % 100000000UL));
    prefs.putString("appass", current.apPass);
  }
}

Settings settingsGet() {
  xSemaphoreTake(mux, portMAX_DELAY);
  Settings s = current;
  xSemaphoreGive(mux);
  return s;
}

bool settingsSave(const Settings &s) {
  xSemaphoreTake(mux, portMAX_DELAY);
  current = s;
  // putString returns the stored length, so 0 is correct for an empty string.
  bool ok = prefs.putString("ssid", s.ssid) == strlen(s.ssid);
  ok &= prefs.putString("pass", s.pass) == strlen(s.pass);
  ok &= prefs.putString("ip", s.ip) == strlen(s.ip);
  ok &= prefs.putString("gw", s.gateway) == strlen(s.gateway);
  ok &= prefs.putString("mask", s.mask) == strlen(s.mask);
  ok &= prefs.putUChar("res", s.resolution) == 1;
  ok &= prefs.putUChar("quality", s.quality) == 1;
  ok &= prefs.putUChar("fps", s.maxFps) == 1;
  ok &= prefs.putUChar("power", s.powerMode) == 1;
  ok &= prefs.putBool("hmirror", s.hmirror) == 1;
  ok &= prefs.putBool("vflip", s.vflip) == 1;
  ok &= prefs.putBool("batt", s.batterySense) == 1;
  xSemaphoreGive(mux);
  return ok;
}
