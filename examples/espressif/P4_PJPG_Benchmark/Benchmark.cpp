#include <Arduino.h>
#include <PNGdec.h>
#include <UI/detail/JpegMedia.h>
#include <algorithm>
#include "Fixtures.h"

#if !NICE_GFX_UI_HAS_HARDWARE_JPEG
#error This benchmark requires an ESP target with hardware JPEG decoding.
#endif

namespace {
using nice_gfx::Status;
using namespace nice_gfx::htmlui;
constexpr int trials = 9;
constexpr int lookups = 256;
constexpr size_t pixelCount = size_t(fixtureWidth) * fixtureHeight;
const JpegMediaResource resource{pjpgFixture, sizeof(pjpgFixture)};
const MediaDesc media{reinterpret_cast<const uint8_t *>(&resource), fixtureWidth, fixtureHeight, 1, 1, MediaPjpg};
PNG png;

struct PngOutput {
  uint16_t *color = nullptr;
  uint8_t *alpha = nullptr;
  size_t rows = 0;
  ~PngOutput() { heap_caps_free(color); }
};

using DrawResult = decltype(static_cast<PNG_DRAW_CALLBACK *>(nullptr)(static_cast<PNGDRAW *>(nullptr)));
DrawResult decodeRow(PNGDRAW *line) {
  auto &out = *static_cast<PngOutput *>(line->pUser);
  if (line->iPixelType != PNG_PIXEL_TRUECOLOR_ALPHA || line->iBpp != 8 || line->iWidth != fixtureWidth ||
      line->y != int(out.rows) || out.rows >= fixtureHeight) return static_cast<DrawResult>(0);
  auto *color = out.color + out.rows * fixtureWidth;
  auto *alpha = out.alpha + out.rows * fixtureWidth;
  const uint8_t *rgba = line->pPixels;
  for (int x = 0; x < fixtureWidth; ++x, rgba += 4) {
    color[x] = uint16_t((rgba[0] >> 3) << 11 | (rgba[1] >> 2) << 5 | (rgba[2] >> 3));
    alpha[x] = rgba[3];
  }
  ++out.rows;
  return static_cast<DrawResult>(1);
}

bool decodePng(PngOutput &out) {
  // Match the memory placement and output size used by the PJPG cache.
  jpeg_decode_memory_alloc_cfg_t cfg{};
  cfg.buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER;
  size_t allocated = 0;
  out.color = static_cast<uint16_t *>(jpeg_alloc_decoder_mem(pixelCount * 3, &cfg, &allocated));
  if (!out.color || allocated < pixelCount * 3) return false;
  out.alpha = reinterpret_cast<uint8_t *>(out.color + pixelCount);
  if (png.openFLASH(const_cast<uint8_t *>(pngFixture), sizeof(pngFixture), decodeRow) != PNG_SUCCESS) return false;
  int status = png.decode(&out, 0);
  png.close();
  return status == PNG_SUCCESS && out.rows == fixtureHeight;
}

struct Quality {
  uint64_t colorError = 0, alphaError = 0;
  unsigned alphaMax = 0;
};

Quality compare(const PngOutput &reference, const JpegDecodeTarget &actual) {
  Quality result;
  for (int y = 0; y < fixtureHeight; ++y) {
    const uint16_t *color = actual.pixels + y * actual.strideBytes / 2;
    const uint8_t *alpha = actual.alpha + y * actual.alphaStrideBytes;
    for (int x = 0; x < fixtureWidth; ++x) {
      const size_t pos = y * fixtureWidth + x;
      uint16_t a = reference.color[pos], b = color[x];
      result.colorError += abs(int(a >> 11) - int(b >> 11)) * 255u / 31;
      result.colorError += abs(int(a >> 5 & 63) - int(b >> 5 & 63)) * 255u / 63;
      result.colorError += abs(int(a & 31) - int(b & 31)) * 255u / 31;
      unsigned diff = abs(int(reference.alpha[pos]) - int(alpha[x]));
      result.alphaError += diff;
      result.alphaMax = std::max(result.alphaMax, diff);
    }
  }
  return result;
}
} // namespace
#include "FrameSuite.inc.h"
#if NICE_GFX_PJPG_BENCH_KORVO_LCD || NICE_GFX_PJPG_BENCH_P4_LCD
#include "PanelBenchmark.inc.h"
#endif

void runPjpgBenchmark() {
  int64_t pngUs[trials], pjpgUs[trials], cachedUs[trials];
  Quality quality;
  uint64_t attempts = 0, retries = 0;
  for (int trial = 0; trial < trials; ++trial) {
    PngOutput ref;
    detail::JpegMediaCache cache;
    JpegDecodeTarget result;
    bool pngOk = false;
    Status pjpgStatus = Status::NotInitialized;
    for (int pass = 0; pass < 2; ++pass) {
      int64_t start = esp_timer_get_time();
      if ((pass + trial) % 2 == 0) {
        pngOk = decodePng(ref);
        pngUs[trial] = esp_timer_get_time() - start;
      } else {
        pjpgStatus = cache.resolve(media, 0, result);
        pjpgUs[trial] = esp_timer_get_time() - start;
      }
    }
    const auto cold = cache.stats();
    attempts += cold.hardwareDecodeCalls;
    retries += cold.directFlashFallbacks;
    if (!pngOk || pjpgStatus != Status::Ok || !result.alpha || result.width != fixtureWidth ||
        result.height != fixtureHeight || cold.hardwareDecodeCalls != 2 + cold.directFlashFallbacks) {
      Serial.printf("FAIL cold trial=%d png_ok=%d pjpg_status=%u hw_calls=%llu\n", trial, pngOk,
                    unsigned(pjpgStatus), (unsigned long long)cache.stats().hardwareDecodeCalls);
      return;
    }
    bool warmOk = true;
    int64_t start = esp_timer_get_time();
    for (int i = 0; i < lookups; ++i) {
      if (cache.resolve(media, 0, result) != Status::Ok) { warmOk = false; break; }
    }
    cachedUs[trial] = esp_timer_get_time() - start;
    if (!warmOk || cache.stats().cacheHits != lookups || cache.stats().hardwareDecodeCalls != cold.hardwareDecodeCalls) {
      Serial.println("FAIL cached lookup");
      return;
    }
    if (trial == 0) quality = compare(ref, result);
  }
  std::sort(pngUs, pngUs + trials);
  std::sort(pjpgUs, pjpgUs + trials);
  std::sort(cachedUs, cachedUs + trials);
  Serial.printf("PJPG_BENCH size=%ux%u trials=%d png_bytes=%u pjpg_bytes=%u\n",
                unsigned(fixtureWidth), unsigned(fixtureHeight), trials, unsigned(sizeof(pngFixture)), unsigned(sizeof(pjpgFixture)));
  Serial.printf("cold median_us png=%lld pjpg=%lld planes_per_trial=2 total_hw_attempts=%llu direct_flash_retries=%llu\n",
                (long long)pngUs[trials/2], (long long)pjpgUs[trials/2],
                (unsigned long long)attempts, (unsigned long long)retries);
  Serial.printf("warm pjpg_median_us_per_lookup=%.3f lookups=%d hw_decodes=0\n",
                double(cachedUs[trials/2]) / lookups, lookups);
  Serial.printf("quality rgb_mae_0_255=%.2f alpha_mae_0_255=%.2f alpha_max=%u\n",
                double(quality.colorError) / (3 * pixelCount), double(quality.alphaError) / pixelCount, quality.alphaMax);
  framebench::run();
}
