#include "status.h"
#include <WiFi.h>
#include "camera.h"
#include "config.h"
#include "net.h"
#include "power.h"
#include "settings.h"
#include "web.h"

static const char *resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_EXT: return "external";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep-sleep";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    default: return "other";
  }
}

String jsonEscape(const char *in) {
  String o;
  for (; *in; in++) {
    unsigned char c = *in;
    if (c == '"' || c == '\\') {
      o += '\\';
      o += (char)c;
    } else if (c < 0x20) {
      char b[8];
      snprintf(b, sizeof(b), "\\u%04x", c);
      o += b;
    } else {
      o += (char)c;
    }
  }
  return o;
}

static const char *powerName(const Settings &s) { return s.powerMode == POWER_SAVER ? "saver" : "normal"; }

String statusJson() {
  CameraInfo c = camInfo();
  Settings s = settingsGet();
  bool up = netConnected();
  char b[768];
  snprintf(b, sizeof(b),
           "\"rssi\":%d,\"portal\":%s,\"uptime_s\":%lu,\"reset\":\"%s\",\"cpu_mhz\":%u,\"chip_c\":%.1f,"
           "\"heap\":%u,\"heap_min\":%u,\"psram\":%u,\"camera\":\"%s\",\"camera_on\":%s,\"camera_error\":%d,"
           "\"resolution\":\"%s\",\"quality\":%u,\"max_fps\":%u,\"stream_fps\":%.1f,\"streams\":%d,\"frames\":%u,"
           "\"frame_failures\":%u,\"frame_bytes\":%u,\"dongle_ok\":%s,\"power_mode\":\"%s\",\"battery_v\":%.2f}",
           up ? WiFi.RSSI() : 0, netPortalActive() ? "true" : "false", millis() / 1000UL, resetReason(), (unsigned)getCpuFrequencyMhz(),
           temperatureRead(), ESP.getFreeHeap(), ESP.getMinFreeHeap(), ESP.getFreePsram(), c.sensor, c.on ? "true" : "false", c.lastError,
           c.resolution, s.quality, s.maxFps, webStreamFps(), webStreamClients(), c.frames, c.failures, c.lastFrameBytes,
           c.lastFrameBytes && c.lastFrameBytes <= DONGLE_MAX_JPEG ? "true" : "false", powerName(s), batteryVolts());
  return "{\"name\":\"" DEVICE_NAME "\",\"ip\":\"" + (up ? WiFi.localIP().toString() : String("")) + "\",\"ssid\":\"" + jsonEscape(s.ssid) + "\"," + b;
}

void statusPrint() {
  CameraInfo c = camInfo();
  Settings s = settingsGet();
  Serial.println("---- " DEVICE_NAME " status ----");
  if (netConnected()) {
    String ip = WiFi.localIP().toString();
    Serial.printf("ip      %s (%s)  page http://%s/ or http://" DEVICE_NAME ".local/\n", ip.c_str(), s.ip[0] ? "fixed" : "DHCP", ip.c_str());
    Serial.printf("dongle  camera address: %s\n", ip.c_str());
    Serial.printf("wifi    ssid=\"%s\" rssi=%d dBm ch=%d gw=%s mac=%s reconnects=%u\n", s.ssid, WiFi.RSSI(), WiFi.channel(),
                  WiFi.gatewayIP().toString().c_str(), WiFi.macAddress().c_str(), netReconnects());
  } else {
    Serial.printf("wifi    NOT CONNECTED ssid=\"%s\" last_reason=%d\n", s.ssid, netLastDisconnectReason());
  }
  if (netPortalActive())
    Serial.printf("portal  join \"%s\", password %s, open http://%s/config\n", netApName().c_str(), s.apPass, WiFi.softAPIP().toString().c_str());
  Serial.printf("http    requests=%u last_client=%s streams=%d fps=%.1f\n", webRequests(), webLastClient().c_str(), webStreamClients(), webStreamFps());
  Serial.printf("camera  %s %s res=%s q=%u frames=%u failures=%u last_jpeg=%u B err=0x%x\n", c.sensor, c.on ? "ON" : "off", c.resolution, s.quality,
                c.frames, c.failures, c.lastFrameBytes, c.lastError);
  if (c.lastFrameBytes > DONGLE_MAX_JPEG)
    Serial.printf("WARNING last_jpeg is over %u B: BambuHelper will refuse it. Lower the resolution or raise the quality number.\n", DONGLE_MAX_JPEG);
  Serial.printf("system  up=%lus reset=%s cpu=%uMHz chip=%.1fC heap=%u (min %u) psram=%u\n", millis() / 1000UL, resetReason(),
                (unsigned)getCpuFrequencyMhz(), temperatureRead(), ESP.getFreeHeap(), ESP.getMinFreeHeap(), ESP.getFreePsram());
  if (s.batterySense) Serial.printf("power   mode=%s battery=%.2fV\n", powerName(s), batteryVolts());
  else Serial.printf("power   mode=%s battery=not measured\n", powerName(s));
}
