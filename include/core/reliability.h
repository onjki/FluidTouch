#pragma once
#include <Arduino.h>
namespace Reliability {
void begin();
void noteFrame();
void tick();
void failTrial(const char* reason);
void record(const char* reason);
String history();
const char* target();
const char* status();
const char* checkImage(const uint8_t* data, size_t n);
bool canUpdate();
}
