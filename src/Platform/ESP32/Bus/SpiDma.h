#pragma once
#include <driver/spi_master.h>
#include "../../../Core/PixelCodec.h"

namespace nice_gfx { namespace esp32_platform {

// The driver's limit accounts for both the DMA descriptors and the SPI bit
// counter. A maximum of 0x3ffff bits on P4/S31 permits 32764 aligned bytes.
constexpr size_t spiTransferBytes(size_t requested, size_t driverLimit) {
  return (requested < driverLimit ? requested : driverLimit) & ~size_t(3);
}

inline esp_err_t spiDmaResult(esp_err_t error, const spi_transaction_t *transaction) {
  if (transaction && (transaction->flags & (SPI_TRANS_DMA_TX_FAIL | SPI_TRANS_DMA_RX_FAIL)))
    return ESP_FAIL;  // Data loss is an I/O error, even when IDF reports INVALID_STATE.
  return error;
}

inline esp_err_t collectSpiTransaction(spi_device_handle_t device, unsigned &pending) {
  spi_transaction_t *completed = nullptr;
  const esp_err_t error = spi_device_get_trans_result(device, &completed, portMAX_DELAY);
  // IDF 6.1.1 returns the descriptor even on DMA failure. Only a result
  // without a descriptor leaves the transfer in flight.
  if (completed) --pending;
  return spiDmaResult(error, completed);
}

// The caller bounds count by the DMA staging capacity. Copy whole encoded
// pixels from the initialized prefix, including for three-byte wire formats.
inline void prepareSpiSolid(uint8_t *out, uint16_t color, size_t count, PixelFormat format) {
  if (!count) return;
  encodePixels(out, reinterpret_cast<const uint8_t *>(&color), 1, PixelOrder::Native, format);
  const size_t bpp = wirePixelBytes(format);
  const size_t bytes = count * bpp;
  for (size_t filled = bpp; filled < bytes; ) {
    const size_t remaining = bytes - filled;
    const size_t copy = filled < remaining ? filled : remaining;
    memcpy(out + filled, out, copy);
    filled += copy;
  }
}

} } // namespace nice_gfx::esp32_platform
