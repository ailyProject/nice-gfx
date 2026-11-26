#pragma once
#include "../Core/BuildConfig.h"
#include "../Core/Status.h"

namespace nice_gfx { namespace detail {

class BacklightOutput {
 public:
  BacklightOutput() = default;
  ~BacklightOutput();
  BacklightOutput(const BacklightOutput &) = delete;
  BacklightOutput &operator=(const BacklightOutput &) = delete;

  Status bind(int pin, bool activeHigh);
  bool bound() const { return pin_ >= 0; }
  int pin() const { return pin_; }
  bool activeHigh() const { return activeHigh_; }
  Status checkLevel(uint8_t logicalLevel) const;
  Status write(uint8_t logicalLevel);
#if NICE_GFX_NATIVE_IDF
  Status configurePwm(int channel, int timer);
#endif

 private:
  int pin_ = -1;
  bool activeHigh_ = true;
  bool pwmActive_ = false;
#if NICE_GFX_NATIVE_IDF
  int8_t channel_ = -1;
  int8_t timer_ = -1;
#endif
};

} } // namespace nice_gfx::detail
