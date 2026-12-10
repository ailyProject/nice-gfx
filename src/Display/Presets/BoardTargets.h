#pragma once
#include "../../Platform/ESP32/SdkCapabilities.h"

namespace nice_gfx { namespace detail {

// Arduino variants are string literals. Custom board packages may share the
// same variant directory while publishing a different ARDUINO_<board> macro.
constexpr bool sameBoardVariant(const char *selected, const char *expected) {
  return *selected == *expected &&
         (*selected == '\0' || sameBoardVariant(selected + 1, expected + 1));
}

#if defined(CONFIG_IDF_TARGET_ESP32S31) && defined(ARDUINO_VARIANT)
constexpr bool espMosaicoVariant = sameBoardVariant(ARDUINO_VARIANT, "esp_mosaico");
#else
constexpr bool espMosaicoVariant = false;
#endif

} } // namespace nice_gfx::detail
