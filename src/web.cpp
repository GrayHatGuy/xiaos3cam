#include "web.h"
#include <WiFi.h>
#include <lwip/sockets.h>
#include "camera.h"
#include "config.h"
#include "esp_http_server.h"
#include "net.h"
#include "pages.h"
#include "settings.h"
#include "status.h"

static httpd_handle_t mainServer = nullptr, streamServer = nullptr;

// ---------------------------------------------------------------- request log

static portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;
static uint32_t requests = 0;
static uint32_t lastClient = 0;  // IPv4, network byte order

static void track(httpd_req_t *req) {
  sockaddr_in6 a;
  socklen_t n = sizeof(a);
  if (getpeername(httpd_req_to_sockfd(req), (sockaddr *)&a, &n) != 0) return;
  uint32_t ip = a.sin6_family == AF_INET ? ((sockaddr_in *)&a)->sin_addr.s_addr : a.sin6_addr.un.u32_addr[3];
  if (ip == (uint32_t)WiFi.localIP()) return;  // our own self-test
  portENTER_CRITICAL(&logMux);
  requests++;
  lastClient = ip;
  portEXIT_CRITICAL(&logMux);
}

uint32_t webRequests() { return requests; }
String webLastClient() { return lastClient ? IPAddress(lastClient).toString() : String("none yet"); }

// ---------------------------------------------------------------- stream
// The HTTP handler only sends the headers and hands its socket to streamTask. The
// server task stays free, and one capture is shared by every viewer.

#define BOUNDARY "xiaos3camframe"
struct Viewer {
  httpd_handle_t server;
  int fd;
};
static Viewer viewers[MAX_STREAM_CLIENTS];
static SemaphoreHandle_t viewersMux;
static TaskHandle_t streamTaskHandle;
static volatile int viewerCount = 0;
static volatile float fps = 0;

int webStreamClients() { return viewerCount; }
float webStreamFps() { return viewerCount ? fps : 0; }

static bool sendAll(int fd, const uint8_t *p, size_t n, uint32_t deadline) {
  while (n) {
    int r = send(fd, p, n, 0);
    if (r <= 0 || (int32_t)(millis() - deadline) > 0) return false;
    p += r;
    n -= r;
  }
  return true;
}

static void dropViewer(int i) {  // call with viewersMux held
  viewers[i].fd = -1;
  viewerCount--;
}

// The server calls this for every socket it closes. Taking the mutex means a
// descriptor can't be closed (and reused) while streamTask is writing to it.
static void onClose(httpd_handle_t server, int fd) {
  xSemaphoreTake(viewersMux, portMAX_DELAY);
  for (int i = 0; i < MAX_STREAM_CLIENTS; i++)
    if (viewers[i].fd == fd) dropViewer(i);
  xSemaphoreGive(viewersMux);
  close(fd);
}

static void streamTask(void *) {
  Frame f;
  uint32_t windowStart = millis(), windowFrames = 0;
  for (;;) {
    if (viewerCount == 0) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      windowStart = millis();
      windowFrames = 0;
      fps = 0;
      continue;
    }
    uint32_t t0 = millis();
    Settings s = settingsGet();
    uint32_t cap = s.powerMode == POWER_SAVER ? min(s.maxFps, SAVER_MAX_FPS) : s.maxFps;

    if (camGetJpeg(f)) {
      char head[112];
      int hn = snprintf(head, sizeof(head), "--" BOUNDARY "\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", (unsigned)f.len);
      xSemaphoreTake(viewersMux, portMAX_DELAY);
      for (int i = 0; i < MAX_STREAM_CLIENTS; i++) {
        if (viewers[i].fd < 0) continue;
        uint32_t deadline = millis() + 3000;
        bool ok = sendAll(viewers[i].fd, (uint8_t *)head, hn, deadline) && sendAll(viewers[i].fd, f.buf, f.len, deadline)
                  && sendAll(viewers[i].fd, (const uint8_t *)"\r\n", 2, deadline);
        if (ok) {
          httpd_sess_update_lru_counter(viewers[i].server, viewers[i].fd);  // don't recycle a live stream
        } else {
          httpd_sess_trigger_close(viewers[i].server, viewers[i].fd);
          dropViewer(i);
        }
      }
      xSemaphoreGive(viewersMux);
      windowFrames++;
    } else {
      delay(500);  // camera failing, don't spin
    }

    if (millis() - windowStart >= 2000) {
      fps = windowFrames * 1000.0f / (millis() - windowStart);
      windowStart = millis();
      windowFrames = 0;
    }
    uint32_t spent = millis() - t0, period = 1000 / cap;
    delay(spent < period ? period - spent : 1);
  }
}

static esp_err_t streamHandler(httpd_req_t *req) {
  track(req);
  static const char HEAD[] =
    "HTTP/1.1 200 OK\r\nContent-Type: multipart/x-mixed-replace;boundary=" BOUNDARY
    "\r\nCache-Control: no-store\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n";
  int fd = httpd_req_to_sockfd(req);
  bool added = false;
  xSemaphoreTake(viewersMux, portMAX_DELAY);
  for (int i = 0; i < MAX_STREAM_CLIENTS && !added; i++) {
    if (viewers[i].fd >= 0) continue;
    if (httpd_send(req, HEAD, sizeof(HEAD) - 1) != (int)sizeof(HEAD) - 1) break;
    timeval tv = {2, 0};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    viewers[i].server = req->handle;
    viewers[i].fd = fd;
    viewerCount++;
    added = true;
  }
  xSemaphoreGive(viewersMux);
  if (!added) {
    httpd_resp_set_status(req, "503 Service Unavailable");
    httpd_resp_sendstr(req, "Too many stream viewers");
    return ESP_FAIL;
  }
  xTaskNotifyGive(streamTaskHandle);
  return ESP_OK;  // the session stays open, streamTask writes to it
}

// ---------------------------------------------------------------- pages and API

static esp_err_t captureHandler(httpd_req_t *req) {
  track(req);
  static Frame f;  // handlers run one at a time in the server task
  if (!camGetJpeg(f)) {
    httpd_resp_set_status(req, "503 Service Unavailable");
    return httpd_resp_sendstr(req, "Camera capture failed, see USB log");
  }
  httpd_resp_set_type(req, "image/jpeg");
  httpd_resp_set_hdr(req, "Content-Disposition", "inline; filename=capture.jpg");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  return httpd_resp_send(req, (const char *)f.buf, f.len);  // sends Content-Length, not chunked
}

static esp_err_t sendJson(httpd_req_t *req, const String &body) {
  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, body.c_str(), body.length());
}

static esp_err_t redirectToConfig(httpd_req_t *req) {
  static char url[48];
  snprintf(url, sizeof(url), "http://%s/config", WiFi.softAPIP().toString().c_str());
  httpd_resp_set_status(req, "302 Found");
  httpd_resp_set_hdr(req, "Location", url);
  return httpd_resp_send(req, nullptr, 0);
}

static esp_err_t indexHandler(httpd_req_t *req) {
  track(req);
  if (!settingsGet().ssid[0]) return redirectToConfig(req);
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  return httpd_resp_sendstr(req, INDEX_HTML);
}

static esp_err_t configPageHandler(httpd_req_t *req) {
  track(req);
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  return httpd_resp_sendstr(req, CONFIG_HTML);
}

static esp_err_t statusHandler(httpd_req_t *req) {
  track(req);
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  return sendJson(req, statusJson());
}

// Phones probe random URLs to detect a captive portal: send them to the setup page.
static esp_err_t notFoundHandler(httpd_req_t *req, httpd_err_code_t) {
  if (netPortalActive()) return redirectToConfig(req);
  httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Not found");
  return ESP_FAIL;
}

static esp_err_t configGetHandler(httpd_req_t *req) {
  Settings s = settingsGet();
  String j = "{\"ssid\":\"" + jsonEscape(s.ssid) + "\",\"has_pass\":" + (s.pass[0] ? "true" : "false");
  j += String(",\"ip\":\"") + s.ip + "\",\"gateway\":\"" + s.gateway + "\",\"mask\":\"" + s.mask + "\"";
  j += String(",\"cur_ip\":\"") + (netConnected() ? WiFi.localIP().toString() : String("")) + "\"";
  j += String(",\"cur_gateway\":\"") + (netConnected() ? WiFi.gatewayIP().toString() : String("")) + "\"";
  j += String(",\"res\":") + s.resolution + ",\"quality\":" + s.quality + ",\"fps\":" + s.maxFps + ",\"power\":" + s.powerMode;
  j += String(",\"hmirror\":") + (s.hmirror ? "true" : "false") + ",\"vflip\":" + (s.vflip ? "true" : "false");
  j += String(",\"battery\":") + (s.batterySense ? "true" : "false") + ",\"battery_ok\":" + (BATTERY_PIN >= 0 ? "true" : "false");
  j += ",\"resolutions\":[";
  for (int i = 0; i < camResolutionCount(); i++) j += String(i ? "," : "") + "\"" + camResolutionName(i) + "\"";
  return sendJson(req, j + "]}");
}

static esp_err_t scanHandler(httpd_req_t *req) {
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return sendJson(req, "{\"scanning\":true}");
  if (n < 0) {
    bool started = WiFi.scanNetworks(true) != WIFI_SCAN_FAILED;
    return sendJson(req, started ? "{\"scanning\":true}" : "{\"scanning\":false,\"networks\":[]}");
  }
  String j = "{\"scanning\":false,\"networks\":[";
  for (int i = 0; i < n; i++) {
    j += String(i ? "," : "") + "{\"ssid\":\"" + jsonEscape(WiFi.SSID(i).c_str()) + "\",\"rssi\":" + WiFi.RSSI(i)
         + ",\"open\":" + (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false") + "}";
  }
  WiFi.scanDelete();
  return sendJson(req, j + "]}");
}

static int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Reads one form field. False if it is missing, malformed or too long for out.
static bool formField(const char *body, const char *key, char *out, size_t size) {
  char raw[256];
  if (httpd_query_key_value(body, key, raw, sizeof(raw)) != ESP_OK) return false;
  size_t n = 0;
  for (const char *p = raw; *p; p++) {
    char c = *p;
    if (c == '+') c = ' ';
    else if (c == '%') {
      int hi = hexVal(p[1]), lo = hi < 0 ? -1 : hexVal(p[2]);
      if (lo < 0) return false;
      c = (char)(hi * 16 + lo);
      p += 2;
    }
    if (c == 0 || n + 1 >= size) return false;
    out[n++] = c;
  }
  out[n] = 0;
  return true;
}

static bool formInt(const char *body, const char *key, int lo, int hi, int &out) {
  char v[8];
  if (!formField(body, key, v, sizeof(v)) || !v[0]) return false;
  char *end;
  long n = strtol(v, &end, 10);
  if (*end || n < lo || n > hi) return false;
  out = n;
  return true;
}

static esp_err_t reject(httpd_req_t *req, const char *why) {
  httpd_resp_set_status(req, "400 Bad Request");
  return httpd_resp_sendstr(req, why);
}

static esp_err_t configPostHandler(httpd_req_t *req) {
  track(req);
  // Browsers won't send this header cross-site, so other web pages can't change the settings.
  if (httpd_req_get_hdr_value_len(req, "X-Config") == 0) return reject(req, "Use the config page");
  static char body[1024];
  if (req->content_len >= sizeof(body)) return reject(req, "Form too large");
  size_t got = 0;
  while (got < req->content_len) {
    int r = httpd_req_recv(req, body + got, req->content_len - got);
    if (r <= 0) return ESP_FAIL;
    got += r;
  }
  body[got] = 0;

  Settings old = settingsGet(), s = old;
  int res, quality, maxFps, power, hmirror, vflip, battery;
  if (!formField(body, "ssid", s.ssid, sizeof(s.ssid)) || !s.ssid[0]) return reject(req, "Choose a Wi-Fi network (name up to 32 characters)");
  char pass[65];
  if (!formField(body, "pass", pass, sizeof(pass))) return reject(req, "Wi-Fi password is too long");
  size_t pl = strlen(pass);
  if (pl > 0 && pl < 8) return reject(req, "Wi-Fi password must be at least 8 characters");
  // Blank keeps the saved password for the same network, or means an open network for a new one.
  if (pl > 0 || strcmp(s.ssid, old.ssid) != 0) strlcpy(s.pass, pass, sizeof(s.pass));

  if (!formField(body, "ip", s.ip, sizeof(s.ip)) || !formField(body, "gateway", s.gateway, sizeof(s.gateway))
      || !formField(body, "mask", s.mask, sizeof(s.mask)))
    return reject(req, "Fixed IP settings are not valid");
  if (s.ip[0]) {
    IPAddress ip, gw, mask;
    if (!ip.fromString(s.ip) || !gw.fromString(s.gateway) || !mask.fromString(s.mask)) return reject(req, "Fixed IP needs a valid address, gateway and subnet mask");
    if (((uint32_t)ip & (uint32_t)mask) != ((uint32_t)gw & (uint32_t)mask)) return reject(req, "Fixed IP and gateway are not in the same subnet");
    if ((uint32_t)ip == (uint32_t)gw) return reject(req, "Fixed IP is the same as the gateway");
  }

  if (!formInt(body, "res", 0, camResolutionCount() - 1, res) || !formInt(body, "quality", 10, 40, quality) || !formInt(body, "fps", 1, 25, maxFps)
      || !formInt(body, "power", 0, 1, power) || !formInt(body, "hmirror", 0, 1, hmirror) || !formInt(body, "vflip", 0, 1, vflip)
      || !formInt(body, "battery", 0, 1, battery))
    return reject(req, "A camera or power setting is out of range");
  s.resolution = res;
  s.quality = quality;
  s.maxFps = maxFps;
  s.powerMode = power;
  s.hmirror = hmirror;
  s.vflip = vflip;
  s.batterySense = BATTERY_PIN >= 0 && battery;

  if (!settingsSave(s)) {
    httpd_resp_set_status(req, "500 Internal Server Error");
    return httpd_resp_sendstr(req, "Could not write settings to flash");
  }
  bool netChanged = strcmp(s.ssid, old.ssid) || strcmp(s.pass, old.pass) || strcmp(s.ip, old.ip)
                    || (s.ip[0] && (strcmp(s.gateway, old.gateway) || strcmp(s.mask, old.mask)));
  if (netChanged) netScheduleRestart(1500);
  else camReconfigure();
  return sendJson(req, netChanged ? "{\"restart\":true}" : "{\"restart\":false}");
}

// ---------------------------------------------------------------- start-up

static void route(httpd_handle_t server, const char *uri, httpd_method_t method, esp_err_t (*handler)(httpd_req_t *)) {
  httpd_uri_t u;
  memset(&u, 0, sizeof(u));
  u.uri = uri;
  u.method = method;
  u.handler = handler;
  httpd_register_uri_handler(server, &u);
}

bool webBegin() {
  viewersMux = xSemaphoreCreateMutex();
  for (auto &v : viewers) v.fd = -1;
  xTaskCreate(streamTask, "stream", 4096, nullptr, 5, &streamTaskHandle);

  httpd_config_t c = HTTPD_DEFAULT_CONFIG();
  c.server_port = HTTP_PORT;
  c.stack_size = 8192;
  c.max_uri_handlers = 10;
  c.max_open_sockets = 5;  // both servers together must stay under lwIP's 16 sockets
  c.lru_purge_enable = true;
  c.close_fn = onClose;
  if (httpd_start(&mainServer, &c) != ESP_OK) return false;
  route(mainServer, "/", HTTP_GET, indexHandler);
  route(mainServer, "/config", HTTP_GET, configPageHandler);
  route(mainServer, "/capture", HTTP_GET, captureHandler);
  route(mainServer, "/stream", HTTP_GET, streamHandler);
  route(mainServer, "/status", HTTP_GET, statusHandler);
  route(mainServer, "/api/config", HTTP_GET, configGetHandler);
  route(mainServer, "/api/config", HTTP_POST, configPostHandler);
  route(mainServer, "/api/scan", HTTP_GET, scanHandler);
  httpd_register_err_handler(mainServer, HTTPD_404_NOT_FOUND, notFoundHandler);

  c.server_port = STREAM_PORT;
  c.ctrl_port += 1;
  c.stack_size = 4096;
  c.max_uri_handlers = 1;
  c.max_open_sockets = MAX_STREAM_CLIENTS + 1;  // one spare to answer "too many viewers"
  c.lru_purge_enable = false;                   // a new viewer must not kick out an old one
  if (httpd_start(&streamServer, &c) != ESP_OK) return false;
  route(streamServer, "/stream", HTTP_GET, streamHandler);
  return true;
}

bool webSelfTest() {
  WiFiClient c;
  if (!c.connect(WiFi.localIP(), HTTP_PORT, 2000)) return false;
  c.print("GET /capture HTTP/1.1\r\nHost: self\r\nConnection: close\r\n\r\n");
  c.setTimeout(5);  // seconds
  String line = c.readStringUntil('\n');
  c.stop();
  return line.startsWith("HTTP/1.1 200");
}
