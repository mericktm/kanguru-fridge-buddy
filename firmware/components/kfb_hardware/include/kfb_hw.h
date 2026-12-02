#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"
#include "board_pins.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Shared I2C master bus (touch + IMU). The ESP-IDF i2c_master driver
 * serialises access between devices, so tasks may use it concurrently. */
esp_err_t kfb_hw_i2c_init(void);
i2c_master_bus_handle_t kfb_hw_i2c_bus(void);

/* Scans 0x08..0x77. Returns number of responding addresses (may exceed max). */
int kfb_hw_i2c_scan(uint8_t *found, int max);

/* SPI bus for the LCD (DMA enabled). */
esp_err_t kfb_hw_spi_init(void);

/* Installs the per-pin GPIO ISR service exactly once. Every driver that
 * needs a GPIO interrupt calls this instead of gpio_install_isr_service(). */
esp_err_t kfb_hw_gpio_isr_init(void);

#ifdef __cplusplus
}
#endif
