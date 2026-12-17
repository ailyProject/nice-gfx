#pragma once
#include <esp_idf_version.h>
#include <esp_efuse.h>

namespace nice_gfx { namespace platform {
inline bool flashEncryptionEnabled() {
  return esp_efuse_is_flash_encryption_enabled();
}
}}
