#include "power.h"
#include <WiFi.h>
#include "camera.h"
#include "config.h"
#include "net.h"
#include "settings.h"
#include "web.h"

static float volts = 0;

float batteryVolts() { return volts; }

#if BATTERY_PIN >= 0
static float readBattery() {
  uint32_t mv = 0;
  for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(BATTERY_PIN);
  return mv / 16 * BATTERY_DIVIDER / 1000.0f;
}

static void lowBatterySleep() {
  Serial.printf("[pwr] battery low (%.2f V), deep sleep, recheck in %u s\n", volts, (unsigned)BATTERY_RECHECK_S);
  Serial.flush();
  camPowerDown();
  WiFi.mode(WIFI_OFF);
  esp_sleep_enable_timer_wakeup((uint64_t)BATTERY_RECHECK_S * 1000000ULL);
  esp_deep_sleep_start();
}

static void batteryLoop(bool enabled) {
  static uint32_t last = 0;
  static int low = 0;
  if (!enabled) {
    volts = 0;
    low = 0;
  } else if (millis() - last >= 10000) {
    last = millis();
    volts = readBattery();
    low = (volts > BATTERY_PRESENT_V && volts < BATTERY_CUTOFF_V) ? low + 1 : 0;
    if (low >= 6) lowBatterySleep();  // about a minute of low readings
  }
}
#endif

void powerBegin() {
#if BATTERY_PIN >= 0
  if (!settingsGet().batterySense) return;
  volts = readBattery();
  // Only after a timer wake: a manual reset always leaves time to reach the config page.
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER && volts > BATTERY_PRESENT_V && volts < BATTERY_RESUME_V)
    lowBatterySleep();
#endif
}

void powerLoop() {
  Settings s = settingsGet();
  bool saver = s.powerMode == POWER_SAVER;
  bool busy = webStreamClients() > 0 || netPortalActive();
  // Normal mode also keeps the radio awake while a dongle is polling /capture.
  if (!saver && millis() - camLastUseMs() < 6000) busy = true;

  // Re-applied only when something changed (a new connection counts as a change).
  static int applied = -1;
  int want = (saver ? 1 : 0) | (busy ? 2 : 0) | (netConnected() ? 4 : 0);
  if (want != applied) {
    applied = want;
    setCpuFrequencyMhz(saver && !busy ? CPU_MHZ_SAVER : CPU_MHZ_ACTIVE);
    // MIN_MODEM still hears every broadcast; MAX_MODEM can miss ARP and look offline.
    WiFi.setSleep(busy ? WIFI_PS_NONE : WIFI_PS_MIN_MODEM);
    WiFi.setTxPower(saver ? WIFI_POWER_11dBm : WIFI_POWER_19_5dBm);
  }
#if BATTERY_PIN >= 0
  batteryLoop(s.batterySense);
#endif
}
