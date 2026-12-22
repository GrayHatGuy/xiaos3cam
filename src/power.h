#pragma once
#include <Arduino.h>

void powerBegin();     // may go straight back to deep sleep if the battery is still low
void powerLoop();
float batteryVolts();  // 0 when not measured
