// c++ -std=c++17 -O2 -Itests/Platform/stubs -Isrc tests/Platform/esp32_spi.cpp
#include "Platform/ESP32/Bus/SpiDma.h"
#include <cassert>
#include <cstring>

using namespace nice_gfx;
using namespace nice_gfx::esp32_platform;

static_assert(spiTransferBytes(32768, 0x3ffff / 8) == 32764, "P4 and S31 bit limit");
static_assert(spiTransferBytes(32768, (1 << 18) / 8) == 32768, "S3 full chunk");
static_assert(spiTransferBytes(4096, (1 << 24) / 8) == 4096, "ESP32 requested chunk");
static_assert(spiTransferBytes(4096, 3) == 0, "No complete DMA word");

static void testDmaCompletion() {
  unsigned pending = 2;
  TestSpiDevice device{nullptr, ESP_ERR_TIMEOUT};
  assert(collectSpiTransaction(&device, pending) == ESP_ERR_TIMEOUT);
  assert(pending == 2);

  // Both a failure and a descriptor arrive. Waiting for the same descriptor
  // again would block forever after the second transfer has been collected.
  spi_transaction_t failed{SPI_TRANS_DMA_TX_FAIL};
  device = {&failed, ESP_ERR_INVALID_STATE};
  assert(collectSpiTransaction(&device, pending) == ESP_FAIL);
  assert(pending == 1);
  spi_transaction_t ok{0};
  device = {&ok, ESP_OK};
  assert(collectSpiTransaction(&device, pending) == ESP_OK);
  assert(pending == 0);

  failed.flags = SPI_TRANS_DMA_RX_FAIL;
  assert(spiDmaResult(ESP_ERR_INVALID_STATE, &failed) == ESP_FAIL);
  assert(spiDmaResult(ESP_OK, &failed) == ESP_FAIL);
  assert(spiDmaResult(ESP_ERR_INVALID_STATE, &ok) == ESP_ERR_INVALID_STATE);
}

static void testSolid(PixelFormat format) {
  const size_t bpp = wirePixelBytes(format);
  const uint16_t colors[] = {0, 0xffff, 0x52a7, 0xf800, 0x07e0, 0x001f};
  const size_t counts[] = {0, 1, 2, 3, 5, 7, 8, 9, 127, 4096/bpp, 32764/bpp, 32768/bpp};
  uint8_t bytes[32768 + 2];
  for (const uint16_t color : colors) {
    uint8_t expected[3];
    encodePixels(expected, reinterpret_cast<const uint8_t *>(&color), 1, PixelOrder::Native, format);
    for (const size_t count : counts) {
      std::memset(bytes, 0xa5, sizeof(bytes));
      prepareSpiSolid(bytes + 1, color, count, format);
      assert(bytes[0] == 0xa5 && bytes[1 + count*bpp] == 0xa5);
      for (size_t i = 0; i < count; ++i)
        assert(std::memcmp(bytes + 1 + i*bpp, expected, bpp) == 0);
    }
  }
}

int main() {
  testDmaCompletion();
  testSolid(PixelFormat::RGB565);
  testSolid(PixelFormat::RGB666);
  testSolid(PixelFormat::RGB888);
}
