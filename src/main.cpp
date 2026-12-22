// xiaos3cam - LAN camera for BambuHelper displays and web browsers.
// Derived from Espressif's CameraWebServer example (Apache-2.0), Seeed XIAO variant.
#include <Arduino.h>
#include "camera.h"
#include "config.h"
#include "net.h"
#include "power.h"
#include "settings.h"
#include "status.h"
#include "web.h"

void setup() {
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxBufferSize(2048);
  Serial.setTxTimeoutMs(20);  // don't stall when no USB terminal is attached
#endif
  Serial.begin(115200);
  delay(1500);  // give the USB terminal time to reattach after a reset
  Serial.println("\n[boot] " DEVICE_NAME " built " __DATE__ " " __TIME__);
  if (!psramFound()) Serial.println("[boot] WARNING: no PSRAM, large resolutions will fail");

  settingsBegin();
  camBegin();
  powerBegin();

  Frame f;
  bool ok = camGetJpeg(f);
  Serial.printf("[cam] self-test %s: %s %s, %u byte JPEG\n", ok ? "PASS" : "FAIL", camInfo().sensor, camInfo().resolution, (unsigned)f.len);
  free(f.buf);

  netBegin();
  if (!webBegin()) Serial.println("[http] ERROR: server did not start");
}

void loop() {
  static uint32_t lastStatus = 0;
  netLoop();
  powerLoop();
  camIdleCheck();
  if (netJustConnected()) {
    Serial.printf("[http] self-test, GET /capture on port %u: %s\n", HTTP_PORT, webSelfTest() ? "PASS" : "FAIL");
    lastStatus = millis() - STATUS_PERIOD_MS;  // report now
  }
  if (millis() - lastStatus >= STATUS_PERIOD_MS) {
    lastStatus = millis();
    statusPrint();
  }
  delay(netPortalActive() ? 10 : 100);
}
