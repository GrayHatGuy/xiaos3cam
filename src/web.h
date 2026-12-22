#pragma once
#include <Arduino.h>

bool webBegin();
int webStreamClients();
float webStreamFps();
uint32_t webRequests();  // requests from other devices (self-test excluded)
String webLastClient();
bool webSelfTest();      // GET /capture on our own LAN address, as a dongle would
