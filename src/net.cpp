#include "net.h"
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include "camera.h"
#include "config.h"
#include "settings.h"

static DNSServer dns;
static bool portal = false;
static bool wasConnected = false, everConnected = false, justConnected = false;
static bool mdnsUp = false;
static uint32_t downSince = 0, lastAttempt = 0, retryMs = RETRY_MIN_MS;
static uint32_t connects = 0;
static volatile int disconnectReason = 0;
static volatile uint32_t restartAt = 0;

bool netConnected() { return WiFi.status() == WL_CONNECTED; }
bool netPortalActive() { return portal; }
int netLastDisconnectReason() { return disconnectReason; }
uint32_t netReconnects() { return connects ? connects - 1 : 0; }

bool netJustConnected() {
  bool r = justConnected;
  justConnected = false;
  return r;
}

String netApName() {
  char n[32];
  snprintf(n, sizeof(n), DEVICE_NAME "-%04X", (unsigned)((ESP.getEfuseMac() >> 32) & 0xFFFF));
  return n;
}

void netScheduleRestart(uint32_t delayMs) {
  uint32_t t = millis() + delayMs;
  restartAt = t ? t : 1;
}

static void connect() {
  Settings s = settingsGet();
  Serial.printf("[net] connecting to \"%s\"\n", s.ssid);
  WiFi.disconnect();
  IPAddress ip, gw, mask;
  if (s.ip[0] && ip.fromString(s.ip) && gw.fromString(s.gateway) && mask.fromString(s.mask)) WiFi.config(ip, gw, mask, gw);
  WiFi.begin(s.ssid, s.pass[0] ? s.pass : nullptr);
  lastAttempt = millis();
}

static void startPortal() {
  if (portal) return;
  WiFi.mode(WIFI_AP_STA);  // station side stays available for scanning and retries
  if (!WiFi.softAP(netApName().c_str(), settingsGet().apPass)) {
    Serial.println("[net] ERROR: could not start the setup access point");
    downSince = millis();  // try again later
    return;
  }
  delay(100);
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());
  portal = true;
  Serial.println("[net] setup portal open");
}

static void stopPortal() {
  dns.stop();
  WiFi.softAPdisconnect(true);
  portal = false;
  Serial.println("[net] setup portal closed (config stays available at /config)");
}

void netBegin() {
  WiFi.persistent(false);
  WiFi.setHostname(DEVICE_NAME);
  WiFi.onEvent(
    [](WiFiEvent_t, WiFiEventInfo_t info) {
      int r = info.wifi_sta_disconnected.reason;
      if (r != WIFI_REASON_ASSOC_LEAVE) disconnectReason = r;  // that one is our own retry
    },
    ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);  // handled below, with backoff
  downSince = millis();
  if (settingsGet().ssid[0]) connect();
  else startPortal();
}

void netLoop() {
  uint32_t now = millis();
  if (restartAt && (int32_t)(now - restartAt) >= 0) {
    Serial.println("[net] restarting to apply network settings");
    camPowerDown();
    delay(100);
    ESP.restart();
  }

  if (portal) dns.processNextRequest();

  bool up = netConnected();
  if (up && !wasConnected) {
    everConnected = justConnected = true;
    connects++;
    retryMs = RETRY_MIN_MS;
    if (!mdnsUp && MDNS.begin(DEVICE_NAME)) {
      MDNS.addService("http", "tcp", HTTP_PORT);
      mdnsUp = true;
    }
  } else if (!up && wasConnected) {
    downSince = now;
    lastAttempt = now - retryMs;  // first retry immediately
    Serial.printf("[net] Wi-Fi lost, reason %d\n", disconnectReason);
  }
  wasConnected = up;

  if (up) {
    if (portal && WiFi.softAPgetStationNum() == 0) stopPortal();
    return;
  }

  // Retrying hops channels and would kick a phone off the setup page, so wait for it to leave.
  bool someoneConfiguring = portal && WiFi.softAPgetStationNum() > 0;
  bool haveWifi = settingsGet().ssid[0];
  if (haveWifi && !someoneConfiguring && now - lastAttempt >= retryMs) {
    connect();
    retryMs = min(retryMs * 2, RETRY_MAX_MS);
  }
  if (!portal && now - downSince >= (everConnected ? LOST_WIFI_PORTAL_MS : BOOT_CONNECT_MS)) startPortal();
}
