#pragma once

// Compile-time SDK facts shared by transports, media decoders and build
// profiles. Include only target metadata here. Drivers include their own APIs.
#if (defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM) || defined(ESP32)) && defined(__has_include)
#if __has_include(<sdkconfig.h>)
#include <sdkconfig.h>
#endif
#if __has_include(<esp_idf_version.h>)
#include <esp_idf_version.h>
#endif
#if __has_include(<sdkconfig.h>) && __has_include(<soc/soc_caps.h>)
#include <soc/soc_caps.h>
#endif
#endif

// ESP32P4-OLD and ESP32P4X refer to the SDK's minimum silicon revision.
// An SDK with no declared minimum cannot select either variant.
#if defined(CONFIG_ESP_REV_MIN_FULL)
#define NICE_GFX_SDK_MIN_REV_AT_LEAST(revision) (CONFIG_ESP_REV_MIN_FULL >= (revision))
#else
#define NICE_GFX_SDK_MIN_REV_AT_LEAST(revision) 0
#endif
#if defined(CONFIG_IDF_TARGET_ESP32P4) && defined(CONFIG_ESP_REV_MIN_FULL)
#define NICE_GFX_TARGET_ESP32P4_OLD (!NICE_GFX_SDK_MIN_REV_AT_LEAST(300))
#define NICE_GFX_TARGET_ESP32P4X NICE_GFX_SDK_MIN_REV_AT_LEAST(300)
#else
#define NICE_GFX_TARGET_ESP32P4_OLD 0
#define NICE_GFX_TARGET_ESP32P4X 0
#endif

#if defined(ESP_IDF_VERSION) && defined(ESP_IDF_VERSION_VAL)
#define NICE_GFX_IDF_IS(major, minor, patch) (ESP_IDF_VERSION == ESP_IDF_VERSION_VAL(major, minor, patch))
#define NICE_GFX_IDF_AT_LEAST(major, minor, patch) (ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(major, minor, patch))
#else
#define NICE_GFX_IDF_IS(major, minor, patch) 0
#define NICE_GFX_IDF_AT_LEAST(major, minor, patch) 0
#endif

// These two SDKs implement the P4 render driver contracts used by NICE_GFX.
#if (defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM)) && defined(CONFIG_IDF_TARGET_ESP32P4) && \
    (NICE_GFX_IDF_IS(5, 5, 5) || NICE_GFX_IDF_IS(6, 1, 1))
#define NICE_GFX_P4_RENDER_SDK_SUPPORTED 1
#endif
#ifndef NICE_GFX_P4_RENDER_SDK_SUPPORTED
#define NICE_GFX_P4_RENDER_SDK_SUPPORTED 0
#endif

// IDF 6.1.1's frame callbacks support asynchronous MIPI presentation on P4X.
#define NICE_GFX_SDK_P4_ASYNC_MIPI (NICE_GFX_TARGET_ESP32P4X && NICE_GFX_IDF_IS(6, 1, 1))

// Signatures of the audited prebuilt LCD archive or normalized DPI source.
#define NICE_GFX_SDK_MIPI_FLUSH_AUDITED(id) \
    ((NICE_GFX_IDF_IS(5, 5, 5) && (id) == 0xb774170f) || \
     (NICE_GFX_IDF_IS(6, 1, 1) && ((id) == 0xd60cea18 || (id) == 0x51c49c41)))

#if defined(CONFIG_IDF_TARGET_ESP32P4) && NICE_GFX_P4_RENDER_SDK_SUPPORTED && SOC_DMA2D_SUPPORTED && defined(__has_include)
#if __has_include(<esp_private/dma2d.h>) && __has_include(<esp_private/esp_cache_private.h>) && \
    ((ESP_IDF_VERSION_MAJOR == 5 && __has_include(<esp_flash_encrypt.h>)) || \
     (ESP_IDF_VERSION_MAJOR == 6 && __has_include(<esp_efuse.h>)))
#define NICE_GFX_SDK_P4_DMA2D_COPY 1
#endif
#endif
#ifndef NICE_GFX_SDK_P4_DMA2D_COPY
#define NICE_GFX_SDK_P4_DMA2D_COPY 0
#endif

#if NICE_GFX_SDK_P4_DMA2D_COPY && SOC_MIPI_DSI_SUPPORTED && SOC_PPA_SUPPORTED && \
    (!defined(CONFIG_SPIRAM_ECC_ENABLE) || !CONFIG_SPIRAM_ECC_ENABLE) && \
    (!defined(CONFIG_SECURE_FLASH_ENC_ENABLED) || !CONFIG_SECURE_FLASH_ENC_ENABLED)
#define NICE_GFX_SDK_P4_SYSTEM_MODAL_ACCELERATION 1
#else
#define NICE_GFX_SDK_P4_SYSTEM_MODAL_ACCELERATION 0
#endif

#if defined(CONFIG_IDF_TARGET_ESP32S31) && NICE_GFX_IDF_AT_LEAST(6, 1, 0)
#define NICE_GFX_SDK_S31_PIPELINED_RGB 1
#else
#define NICE_GFX_SDK_S31_PIPELINED_RGB 0
#endif

#if defined(SOC_JPEG_DECODE_SUPPORTED) && SOC_JPEG_DECODE_SUPPORTED
#define NICE_GFX_SDK_HAS_JPEG_DECODER 1
#else
#define NICE_GFX_SDK_HAS_JPEG_DECODER 0
#endif

#if NICE_GFX_SDK_HAS_JPEG_DECODER && \
    (!defined(CONFIG_SECURE_FLASH_ENC_ENABLED) || !CONFIG_SECURE_FLASH_ENC_ENABLED) && \
    (!defined(CONFIG_SPIRAM_ENC_EXEMPT) || !CONFIG_SPIRAM_ENC_EXEMPT) && \
    (NICE_GFX_P4_RENDER_SDK_SUPPORTED || (defined(CONFIG_IDF_TARGET_ESP32S31) && ESP_IDF_VERSION_MAJOR == 6 && ESP_IDF_VERSION_MINOR == 1))
#define NICE_GFX_SDK_JPEG_UNINITIALIZED_OUTPUT 1
#else
#define NICE_GFX_SDK_JPEG_UNINITIALIZED_OUTPUT 0
#endif

#if NICE_GFX_SDK_HAS_JPEG_DECODER && defined(CONFIG_IDF_TARGET_ESP32S31) && \
    NICE_GFX_IDF_AT_LEAST(6, 1, 0) && (!defined(CONFIG_SECURE_FLASH_ENC_ENABLED) || !CONFIG_SECURE_FLASH_ENC_ENABLED)
#define NICE_GFX_SDK_JPEG_FLASH_INPUT 1
#else
#define NICE_GFX_SDK_JPEG_FLASH_INPUT 0
#endif

#if NICE_GFX_SDK_HAS_JPEG_DECODER && defined(CONFIG_IDF_TARGET_ESP32P4)
#define NICE_GFX_SDK_P4_JPEG_FRAMEBUFFER 1
#else
#define NICE_GFX_SDK_P4_JPEG_FRAMEBUFFER 0
#endif
