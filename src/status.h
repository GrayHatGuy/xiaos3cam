#pragma once
#include <Arduino.h>

String jsonEscape(const char *in);
String statusJson();
void statusPrint();  // USB serial report
