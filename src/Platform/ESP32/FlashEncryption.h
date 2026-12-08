#pragma once
#include <esp_idf_version.h>
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6,0,0)
#include <esp_efuse.h>
#else
#include <esp_flash_encrypt.h>
#endif

namespace nice_gfx { namespace platform {
inline bool flashEncryptionEnabled() {
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6,0,0)
  return esp_efuse_is_flash_encryption_enabled();
#else
  return esp_flash_encryption_enabled();
#endif
}
}}
