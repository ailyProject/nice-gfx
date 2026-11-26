#include "BacklightOutput.h"

#if NICE_GFX_NATIVE_IDF
#include <driver/gpio.h>
#include <soc/soc_caps.h>
#if SOC_LEDC_SUPPORTED
#include <driver/ledc.h>
#endif
#else
#include "../Platform/Arduino/FastPin.h"
#endif

namespace nice_gfx { namespace detail {

Status BacklightOutput::bind(int pin, bool activeHigh) {
#if NICE_GFX_NATIVE_IDF
  // Some SDK versions implement the validity check with a 64-bit shift.
  if (pin >= SOC_GPIO_PIN_COUNT || !GPIO_IS_VALID_OUTPUT_GPIO(pin)) return Status::InvalidArgument;
#else
#if defined(ARDUINO_ARCH_ESP32)
  if (FastPin::gpioNumber(pin) >= SOC_GPIO_PIN_COUNT) return Status::InvalidArgument;
#endif
  if (!FastPin::valid(pin)) return Status::InvalidArgument;
#endif
  if (bound() && (pin != pin_ || activeHigh != activeHigh_)) return Status::Busy;
  pin_ = pin;
  activeHigh_ = activeHigh;
  return Status::Ok;
}

#if NICE_GFX_NATIVE_IDF

Status BacklightOutput::configurePwm(int channel, int timer) {
#if SOC_LEDC_SUPPORTED
  if (channel < 0 || channel >= LEDC_CHANNEL_MAX || timer < 0 || timer >= LEDC_TIMER_MAX)
    return Status::InvalidArgument;
  if (channel_ >= 0 && (channel_ != channel || timer_ != timer)) return Status::Busy;
  channel_ = channel;
  timer_ = timer;
  return Status::Ok;
#else
  (void)channel;
  (void)timer;
  return Status::Unsupported;
#endif
}

Status BacklightOutput::checkLevel(uint8_t level) const {
  if (!bound()) return Status::Unsupported;
  return (level == 0 || level == 255 || channel_ >= 0) ? Status::Ok : Status::Unsupported;
}

#if SOC_LEDC_SUPPORTED
static void releaseTimer(ledc_timer_t timer) {
  ledc_timer_config_t config{};
  config.speed_mode = LEDC_LOW_SPEED_MODE;
  config.timer_num = timer;
  config.deconfigure = true;
  ledc_timer_pause(config.speed_mode, timer);
  ledc_timer_config(&config);
}
#endif

Status BacklightOutput::write(uint8_t level) {
  const Status allowed = checkLevel(level);
  if (allowed != Status::Ok) return allowed;
  const uint8_t duty = activeHigh_ ? level : 255 - level;
  if (!pwmActive_ && (duty == 0 || duty == 255)) {
    const auto gpio = static_cast<gpio_num_t>(pin_);
    return gpio_set_level(gpio, duty != 0) == ESP_OK &&
           gpio_set_direction(gpio, GPIO_MODE_OUTPUT) == ESP_OK ? Status::Ok : Status::IoError;
  }
#if SOC_LEDC_SUPPORTED
  const auto channel = static_cast<ledc_channel_t>(channel_);
  if (pwmActive_) {
    // 256 of 256 timer ticks is continuously high at 8-bit resolution.
    return ledc_set_duty(LEDC_LOW_SPEED_MODE, channel, duty == 255 ? 256 : duty) == ESP_OK &&
           ledc_update_duty(LEDC_LOW_SPEED_MODE, channel) == ESP_OK ? Status::Ok : Status::IoError;
  }
  ledc_timer_config_t timer{};
  timer.speed_mode = LEDC_LOW_SPEED_MODE;
  timer.timer_num = static_cast<ledc_timer_t>(timer_);
  timer.duty_resolution = LEDC_TIMER_8_BIT;
  timer.freq_hz = 5000;
  timer.clk_cfg = LEDC_AUTO_CLK;
  if (ledc_timer_config(&timer) != ESP_OK) return Status::IoError;

  ledc_channel_config_t output{};
  output.gpio_num = pin_;
  output.speed_mode = timer.speed_mode;
  output.channel = channel;
  output.timer_sel = timer.timer_num;
  output.duty = duty;
  if (ledc_channel_config(&output) != ESP_OK) {
    releaseTimer(timer.timer_num);
    return Status::IoError;
  }
  pwmActive_ = true;
  return Status::Ok;
#else
  return Status::Unsupported;
#endif
}

BacklightOutput::~BacklightOutput() {
#if SOC_LEDC_SUPPORTED
  if (!pwmActive_) return;
  ledc_stop(LEDC_LOW_SPEED_MODE, static_cast<ledc_channel_t>(channel_), !activeHigh_);
  const auto gpio = static_cast<gpio_num_t>(pin_);
  gpio_reset_pin(gpio);
  gpio_set_level(gpio, !activeHigh_);
  gpio_set_direction(gpio, GPIO_MODE_OUTPUT);
  releaseTimer(static_cast<ledc_timer_t>(timer_));
#endif
}

#else // Arduino

Status BacklightOutput::checkLevel(uint8_t level) const {
  if (!bound()) return Status::Unsupported;
  if (level == 0 || level == 255) return Status::Ok;
#if defined(ARDUINO_ARCH_ESP32) && SOC_LEDC_SUPPORTED && ESP_ARDUINO_VERSION_MAJOR >= 2
  return Status::Ok;
#elif defined(ARDUINO_ARCH_CI13XX)
  return (g_APinDescription[pin_].capabilities & PIN_CAP_PWM) ? Status::Ok : Status::Unsupported;
#elif defined(ARDUINO_ARCH_SAMD) && defined(PIN_ATTR_PWM_E) && defined(PIN_ATTR_PWM_F) && defined(PIN_ATTR_PWM_G)
  return (g_APinDescription[pin_].ulPinAttribute & (PIN_ATTR_PWM_E | PIN_ATTR_PWM_F | PIN_ATTR_PWM_G))
      ? Status::Ok : Status::Unsupported;
#elif defined(ARDUINO_ARCH_SAMD)
  return (g_APinDescription[pin_].ulPinAttribute & PIN_ATTR_PWM) ? Status::Ok : Status::Unsupported;
#elif defined(digitalPinHasPWM)
  return digitalPinHasPWM(pin_) ? Status::Ok : Status::Unsupported;
#elif defined(ARDUINO_ARCH_RENESAS)
  return getPinCfgs(pin_, PIN_CFG_REQ_PWM)[0] ? Status::Ok : Status::Unsupported;
#elif defined(ESP8266) || defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_MBED_RP2040)
  return Status::Ok;
#else
  // Some cores silently turn analogWrite into a digital write on non-PWM pins.
  return Status::Unsupported;
#endif
}

Status BacklightOutput::write(uint8_t level) {
  const Status allowed = checkLevel(level);
  if (allowed != Status::Ok) return allowed;
  const uint8_t duty = activeHigh_ ? level : 255 - level;
  if (!pwmActive_ && (duty == 0 || duty == 255)) {
    pinMode(pin_, OUTPUT);
    digitalWrite(pin_, duty ? HIGH : LOW);
    return Status::Ok;
  }
#if defined(ARDUINO_ARCH_ESP32) && SOC_LEDC_SUPPORTED && ESP_ARDUINO_VERSION_MAJOR >= 3
  if (!pwmActive_) {
    if (!ledcAttach(pin_, 5000, 8)) return Status::IoError;
    pwmActive_ = true;
  }
  return ledcWrite(pin_, duty) ? Status::Ok : Status::IoError;
#elif defined(ARDUINO_ARCH_SAMD) || defined(ARDUINO_ARCH_CI13XX) || defined(digitalPinHasPWM) || \
      defined(ARDUINO_ARCH_RENESAS) || defined(ESP8266) || defined(ARDUINO_ARCH_RP2040) || \
      defined(ARDUINO_ARCH_MBED_RP2040) || \
      (defined(ARDUINO_ARCH_ESP32) && SOC_LEDC_SUPPORTED && ESP_ARDUINO_VERSION_MAJOR == 2)
#if defined(ESP8266) && defined(PWMRANGE)
  analogWrite(pin_, (uint32_t(duty) * PWMRANGE + 127) / 255);
#else
  analogWrite(pin_, duty);
#endif
  // Core PWM counters may reserve the top tick. Restore GPIO ownership for
  // the two endpoints so off and full are electrically constant.
  if (duty == 0 || duty == 255) {
#if defined(ARDUINO_ARCH_ESP32) && ESP_ARDUINO_VERSION_MAJOR == 2
    ledcDetachPin(pin_);
#elif defined(ARDUINO_ARCH_MBED)
    // The mbed Arduino core releases its per-pin PwmOut for negative values.
    analogWrite(pin_, -1);
#endif
    pinMode(pin_, OUTPUT);
    digitalWrite(pin_, duty ? HIGH : LOW);
    pwmActive_ = false;
    return Status::Ok;
  }
  pwmActive_ = true;
  return Status::Ok;
#else
  return Status::Unsupported;
#endif
}

BacklightOutput::~BacklightOutput() {
  if (!pwmActive_) return;
#if defined(ARDUINO_ARCH_ESP32) && SOC_LEDC_SUPPORTED && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcDetach(pin_);
#elif defined(ARDUINO_ARCH_ESP32) && SOC_LEDC_SUPPORTED && ESP_ARDUINO_VERSION_MAJOR == 2
  ledcDetachPin(pin_);
#else
  write(0);
#endif
  pinMode(pin_, OUTPUT);
  digitalWrite(pin_, activeHigh_ ? LOW : HIGH);
}

#endif // NICE_GFX_NATIVE_IDF
} } // namespace nice_gfx::detail
