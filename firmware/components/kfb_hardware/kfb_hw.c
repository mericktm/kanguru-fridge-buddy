#include "kfb_hw.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "kfb_hw";

static i2c_master_bus_handle_t s_i2c_bus;
static bool s_spi_ready;
static bool s_isr_ready;

esp_err_t kfb_hw_i2c_init(void)
{
    if (s_i2c_bus) {
        return ESP_OK;
    }
    i2c_master_bus_config_t cfg = {
        .i2c_port = KFB_I2C_PORT,
        .sda_io_num = KFB_PIN_I2C_SDA,
        .scl_io_num = KFB_PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&cfg, &s_i2c_bus), TAG, "i2c bus");
    /* Keep the bus pulled up in light sleep: a floating SDA/SCL can look like
     * bus activity to the touch controller and the IMU. */
    gpio_sleep_sel_dis(KFB_PIN_I2C_SDA);
    gpio_sleep_sel_dis(KFB_PIN_I2C_SCL);
    ESP_LOGI(TAG, "I2C ready (SDA=%d SCL=%d)", KFB_PIN_I2C_SDA, KFB_PIN_I2C_SCL);
    return ESP_OK;
}

i2c_master_bus_handle_t kfb_hw_i2c_bus(void)
{
    return s_i2c_bus;
}

int kfb_hw_i2c_scan(uint8_t *found, int max)
{
    if (!s_i2c_bus) {
        return 0;
    }
    int n = 0;
    for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        if (i2c_master_probe(s_i2c_bus, addr, 20) == ESP_OK) {
            if (found && n < max) {
                found[n] = addr;
            }
            n++;
        }
    }
    return n;
}

esp_err_t kfb_hw_spi_init(void)
{
    if (s_spi_ready) {
        return ESP_OK;
    }
    spi_bus_config_t cfg = {
        .sclk_io_num = KFB_PIN_LCD_SCLK,
        .mosi_io_num = KFB_PIN_LCD_MOSI,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = KFB_LCD_H_RES * KFB_LCD_DRAW_LINES * sizeof(uint16_t),
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(KFB_LCD_HOST, &cfg, SPI_DMA_CH_AUTO), TAG, "spi bus");
    s_spi_ready = true;
    return ESP_OK;
}

esp_err_t kfb_hw_gpio_isr_init(void)
{
    if (s_isr_ready) {
        return ESP_OK;
    }
    ESP_RETURN_ON_ERROR(gpio_install_isr_service(0), TAG, "gpio isr service");
    s_isr_ready = true;
    return ESP_OK;
}
