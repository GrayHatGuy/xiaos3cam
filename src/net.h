#pragma once
#include <Arduino.h>

void netBegin();
void netLoop();
bool netConnected();
bool netPortalActive();
bool netJustConnected();  // true once after each successful connection
String netApName();
int netLastDisconnectReason();
uint32_t netReconnects();
void netScheduleRestart(uint32_t delayMs);
