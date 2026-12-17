#pragma once
#include <stdint.h>

// Minimal host substitute for the IDF 6.1.1 result queue.
using esp_err_t = int;
constexpr esp_err_t ESP_OK = 0, ESP_FAIL = -1, ESP_ERR_INVALID_STATE = 0x103, ESP_ERR_TIMEOUT = 0x107;
constexpr uint32_t SPI_TRANS_DMA_RX_FAIL = 1u << 30, SPI_TRANS_DMA_TX_FAIL = 1u << 31;
constexpr uint32_t portMAX_DELAY = UINT32_MAX;
struct spi_transaction_t { uint32_t flags; };
struct TestSpiDevice {
  spi_transaction_t *completed;
  esp_err_t result;
};
using spi_device_handle_t = TestSpiDevice *;

inline esp_err_t spi_device_get_trans_result(spi_device_handle_t device, spi_transaction_t **completed,
                                            uint32_t) {
  if (device->completed) *completed = device->completed;
  return device->result;
}
