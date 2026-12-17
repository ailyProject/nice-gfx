#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string>

using String = std::string;
enum { LOW = 0, HIGH = 1, OUTPUT = 1 };
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
inline int digitalRead(int) { return LOW; }
inline uint32_t millis() { return 0; }
inline uint32_t micros() { return 0; }
inline void delay(uint32_t) {}
inline long random(long limit) { return limit > 0 ? rand() % limit : 0; }
