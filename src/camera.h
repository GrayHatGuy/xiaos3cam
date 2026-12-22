#pragma once
#include <Arduino.h>

// Caller-owned JPEG buffer. Frames are copied out of the driver, so a slow
// network client never holds the camera.
struct Frame {
  uint8_t *buf = nullptr;
  size_t cap = 0;
  size_t len = 0;
};

struct CameraInfo {
  bool on;
  const char *sensor;
  const char *resolution;
  int lastError;  // esp_err_t of the last init, 0 = OK
  uint32_t frames;
  uint32_t failures;
  uint32_t lastFrameBytes;
};

void camBegin();
bool camGetJpeg(Frame &f);  // starts the camera if it is off
void camReconfigure();      // use newly saved settings from the next frame on
void camIdleCheck();        // turns the camera off when unused
void camPowerDown();
uint32_t camLastUseMs();
CameraInfo camInfo();

uint8_t camResolutionCount();
const char *camResolutionName(uint8_t index);
