#pragma once
#include "BoardTypes.h"

namespace nice_gfx {
// Numeric wiring used by constructors and startup, independent of catalog text.
struct BoardTouchWiring {
  int16_t sda, scl, reset, irq;
  uint8_t address;
};
struct BoardDefaults {
  uint16_t width, height;
  uint8_t rotation;
  uint32_t frequency;
  BoardPins pins;
  BoardTouchWiring touch;
};

enum class BoardPresetId : uint8_t {
#define NICE_GFX_BOARD(name, slot, ...) name = slot,
#include "detail/BoardEntries.inc"
#undef NICE_GFX_BOARD
  Count
};
constexpr size_t BoardPresetCount = static_cast<size_t>(BoardPresetId::Count);

template<BoardPresetId> struct BoardPresetTraits;
#define NICE_GFX_BOARD(name, slot, status, width, height, rotation, frequency, pins, touch) \
  template<> struct BoardPresetTraits<BoardPresetId::name> {                               \
    static constexpr BoardSupport support = BoardSupport::status;                         \
    static constexpr BoardDefaults defaults() {                                            \
      return {width, height, rotation, frequency, pins, touch};                            \
    }                                                                                      \
    static const BoardPresetInfo &info();                                                  \
  };
#include "detail/BoardEntries.inc"
#undef NICE_GFX_BOARD
} // namespace nice_gfx
