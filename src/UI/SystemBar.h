#pragma once
#include <cstdint>

namespace nice_gfx { namespace htmlui {
enum class SystemBarItem : uint16_t {
  Time=1, Wifi=2, Battery=4, Notifications=8, Bluetooth=16,
  Keyboard=32, Gamepad=64, SignalStream=128, Signal=256,
};
constexpr uint16_t SystemBarAll=0x1ff;

// Device/application state is explicit. Updating generated chrome copies the
// time into retained page state; the caller's string may be temporary.
struct SystemBarState {
  const char *time="09:41";
  uint8_t wifi=3;       // 0 disconnected, 1..3 signal strength.
  uint8_t battery=85;  // 0..100 percent.
  bool charging=false;
  uint16_t notifications=0; // 0..999 unread items.
  bool bluetooth=false;
  bool keyboard=false;
  bool gamepad=false;
  uint8_t signalStream=0; // 0..4, independent of Wi-Fi and cellular signal.
  uint8_t signal=0;       // 0..4 signal strength.
  uint16_t visibleMask=SystemBarAll;
};
constexpr bool systemBarItemVisible(const SystemBarState &state,SystemBarItem item) {
  return (state.visibleMask&static_cast<uint16_t>(item))!=0;
}
// A canonical source-page element and its generated per-route presentation.
struct SystemPanelLink { uint16_t page; uint32_t clone,source; };
} }
