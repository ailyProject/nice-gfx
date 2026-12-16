#pragma once

// The compiler emits absolute geometry in physical pixels. This ratio applies
// to intrinsic control dimensions and advances measured on the logical grid.
#ifndef NICE_GFX_PIXEL_RATIO
#define NICE_GFX_PIXEL_RATIO 1
#endif

#ifdef __cplusplus
namespace nice_gfx {
constexpr int devicePixels(int logical) { return logical * NICE_GFX_PIXEL_RATIO; }
}
#endif

// ESP-IDF projects select the native path without defining Arduino board flags.
// Arduino-as-an-IDF-component retains its existing public APIs and transports.
#ifndef NICE_GFX_NATIVE_IDF
#if defined(ESP_PLATFORM) && !defined(ARDUINO) && !defined(ARDUINO_ARCH_ESP32)
#define NICE_GFX_NATIVE_IDF 1
#else
#define NICE_GFX_NATIVE_IDF 0
#endif
#endif

// Both ESP-IDF and WebAssembly use the standard C++ text interfaces.
#if NICE_GFX_NATIVE_IDF || defined(__wasi__)
#define NICE_GFX_STD_TEXT 1
#else
#define NICE_GFX_STD_TEXT 0
#endif
