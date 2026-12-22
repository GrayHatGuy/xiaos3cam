#include "camera.h"
#include "camera_pins.h"
#include "config.h"
#include "esp_camera.h"
#include "settings.h"

struct Resolution {
  const char *name;
  framesize_t size;  // also sets the driver's JPEG buffer size (width * height / 5)
  bool square320;
};

// The index is stored in flash: append new entries, don't reorder.
// The driver in Arduino core 2.0.17 has no 320x320 frame size, so that entry starts
// as VGA (for buffer headroom) and applySquare320() programs the sensor.
static const Resolution RES[] = {
  {"320x240", FRAMESIZE_QVGA, false}, {"320x320", FRAMESIZE_VGA, true},     {"640x480", FRAMESIZE_VGA, false},
  {"800x600", FRAMESIZE_SVGA, false}, {"1024x768", FRAMESIZE_XGA, false},   {"1280x720", FRAMESIZE_HD, false},
  {"1280x1024", FRAMESIZE_SXGA, false}, {"1600x1200", FRAMESIZE_UXGA, false},
};
static const uint8_t RES_COUNT = sizeof(RES) / sizeof(RES[0]);

static SemaphoreHandle_t mux;
static volatile bool on = false;
static volatile uint32_t lastUse = 0;
static uint32_t lastGrab = 0;
static uint32_t lastInitFail = 0;
static uint16_t pid = 0;
static int lastError = 0;
static uint32_t frames = 0, failures = 0, lastBytes = 0;

uint8_t camResolutionCount() { return RES_COUNT; }
const char *camResolutionName(uint8_t i) { return i < RES_COUNT ? RES[i].name : "?"; }
uint32_t camLastUseMs() { return lastUse; }

// Full-height centre square, scaled to 320x320 inside the sensor.
static int applySquare320(sensor_t *s) {
  if (s->id.PID == OV2640_PID) {
    // This sensor's raw call takes (mode, -, -, -, offsetX, offsetY, cropW, cropH, outW, outH).
    const int MODE_SVGA = 1;  // 800x600 readout
    return s->set_res_raw(s, MODE_SVGA, 0, 0, 0, 100, 0, 600, 600, 320, 320, true, true);
  }
  if (s->id.PID == OV3660_PID || s->id.PID == OV5640_PID) {
    // 240x240 sets up the 1:1 crop and scaler; then only the output size changes.
    int r = s->set_framesize(s, FRAMESIZE_240X240);
    if (r) return r;
    r |= s->set_reg(s, 0x3808, 0xFF, 320 >> 8);
    r |= s->set_reg(s, 0x3809, 0xFF, 320 & 0xFF);
    r |= s->set_reg(s, 0x380A, 0xFF, 320 >> 8);
    r |= s->set_reg(s, 0x380B, 0xFF, 320 & 0xFF);
    return r;
  }
  return -1;
}

static void discardFrames(int n) {
  while (n-- > 0) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) return;
    esp_camera_fb_return(fb);
  }
}

static void stopLocked() {
  if (!on) return;
#if PWDN_GPIO_NUM < 0
  // No power-down pin on this board. In battery saver, use the sensor's software
  // standby; the next init resets the sensor, which clears it.
  sensor_t *s = esp_camera_sensor_get();
  if (s && settingsGet().powerMode == POWER_SAVER) {
    if (pid == OV2640_PID) s->set_reg(s, 0x109, 0x10, 0x10);
    else if (pid == OV3660_PID || pid == OV5640_PID) s->set_reg(s, 0x3008, 0x40, 0x40);
  }
#endif
  esp_camera_deinit();  // also stops the sensor clock
#if PWDN_GPIO_NUM >= 0
  digitalWrite(PWDN_GPIO_NUM, HIGH);
#endif
  on = false;
}

static bool startLocked() {
  if (on) return true;
  if (lastError && millis() - lastInitFail < 2000) return false;

  Settings cfg = settingsGet();
  const Resolution &r = RES[cfg.resolution];

  camera_config_t c;
  memset(&c, 0, sizeof(c));
  c.ledc_channel = LEDC_CHANNEL_0;
  c.ledc_timer = LEDC_TIMER_0;
  c.pin_pwdn = PWDN_GPIO_NUM;
  c.pin_reset = RESET_GPIO_NUM;
  c.pin_xclk = XCLK_GPIO_NUM;
  c.pin_sccb_sda = SIOD_GPIO_NUM;
  c.pin_sccb_scl = SIOC_GPIO_NUM;
  c.pin_d0 = Y2_GPIO_NUM;
  c.pin_d1 = Y3_GPIO_NUM;
  c.pin_d2 = Y4_GPIO_NUM;
  c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM;
  c.pin_d5 = Y7_GPIO_NUM;
  c.pin_d6 = Y8_GPIO_NUM;
  c.pin_d7 = Y9_GPIO_NUM;
  c.pin_vsync = VSYNC_GPIO_NUM;
  c.pin_href = HREF_GPIO_NUM;
  c.pin_pclk = PCLK_GPIO_NUM;
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_JPEG;
  c.frame_size = r.size;
  c.jpeg_quality = cfg.quality;
  // One buffer, refilled only after it is read: the fps cap then limits capture
  // work too, instead of the sensor transfer running flat out.
  c.fb_count = 1;
  c.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  c.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;

  lastError = esp_camera_init(&c);
  if (lastError != ESP_OK) {
    lastInitFail = millis();
    failures++;
    Serial.printf("[cam] init failed: 0x%x (%s)\n", lastError, esp_err_to_name(lastError));
    return false;
  }
  on = true;

  sensor_t *s = esp_camera_sensor_get();
  pid = s->id.PID;
  if (r.square320 && applySquare320(s) != 0) Serial.println("[cam] 320x320 not supported by this sensor, sending 640x480");
  // From the stock example: the OV3660 is upside down and oversaturated by default.
  bool flip = cfg.vflip;
  if (pid == OV3660_PID) {
    flip = !flip;
    s->set_brightness(s, 1);
    s->set_saturation(s, -2);
  }
  s->set_vflip(s, flip);
  s->set_hmirror(s, cfg.hmirror);
  discardFrames(3);  // give auto-exposure a start, but stay quick for the first request
  lastGrab = millis();
  return true;
}

void camBegin() { mux = xSemaphoreCreateMutex(); }

bool camGetJpeg(Frame &f) {
  bool ok = false;
  xSemaphoreTake(mux, portMAX_DELAY);
  lastUse = millis();
  if (startLocked()) {
    // The single buffer holds an old frame if nobody has read it recently.
    if (millis() - lastGrab > 250) discardFrames(1);
    camera_fb_t *fb = esp_camera_fb_get();
    if (fb) {
      if (fb->len > f.cap) {
        size_t want = fb->len + fb->len / 4;
        uint8_t *n = (uint8_t *)(psramFound() ? ps_realloc(f.buf, want) : realloc(f.buf, want));
        if (n) {
          f.buf = n;
          f.cap = want;
        }
      }
      if (fb->len <= f.cap) {
        memcpy(f.buf, fb->buf, fb->len);
        f.len = lastBytes = fb->len;
        frames++;
        ok = true;
      }
      esp_camera_fb_return(fb);
    }
    if (!ok) {
      failures++;
      stopLocked();  // full re-init on the next request
    }
    lastGrab = lastUse = millis();
  }
  xSemaphoreGive(mux);
  return ok;
}

void camPowerDown() {
  xSemaphoreTake(mux, portMAX_DELAY);
  stopLocked();
  xSemaphoreGive(mux);
}

void camReconfigure() { camPowerDown(); }  // settings are read at every start

void camIdleCheck() {
  if (!on || millis() - lastUse < CAMERA_IDLE_OFF_MS) return;
  if (xSemaphoreTake(mux, 0) != pdTRUE) return;  // in use right now
  if (on && millis() - lastUse >= CAMERA_IDLE_OFF_MS) {
    stopLocked();
    Serial.println("[cam] idle, powered off");
  }
  xSemaphoreGive(mux);
}

CameraInfo camInfo() {
  CameraInfo i;
  i.on = on;
  i.sensor = pid == OV2640_PID ? "OV2640" : pid == OV3660_PID ? "OV3660" : pid == OV5640_PID ? "OV5640" : pid ? "unknown" : "not detected";
  i.resolution = camResolutionName(settingsGet().resolution);
  i.lastError = lastError;
  i.frames = frames;
  i.failures = failures;
  i.lastFrameBytes = lastBytes;
  return i;
}
