#pragma once

#if defined(ARDUINO_ARCH_ESP32)
#include <esp_arduino_version.h>
#if ESP_ARDUINO_VERSION < ESP_ARDUINO_VERSION_VAL(4, 0, 0)
#error "Arduino-ESP32 4.0.0 or newer is required"
#endif
#endif
#if defined(ESP_PLATFORM) || defined(ARDUINO_ARCH_ESP32)
#include <esp_idf_version.h>
#if ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(6, 1, 1)
#error "ESP-IDF 6.1.1 or newer is required"
#endif
#endif
