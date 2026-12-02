#include "kfb_display.h"

#include "board_pins.h"
#include "kfb_hw.h"

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_check.h"
#include "esp_lcd_gc9a01.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "kfb_display";

#define BL_SPEED_MODE LEDC_LOW_SPEED_MODE
#define BL_TIMER      LEDC_TIMER_0
#define BL_CHANNEL    LEDC_CHANNEL_0
#define BL_RES        LEDC_TIMER_10_BIT
#define BL_MAX_DUTY   1023

/* GC9A01 raw commands for sleep handling */
#define LCD_CMD_SLPIN   0x10
#define LCD_CMD_SLPOUT  0x11
#define LCD_CMD_DISPOFF 0x28
#define LCD_CMD_DISPON  0x29

static esp_lcd_panel_io_handle_t s_io;
static esp_lcd_panel_handle_t s_panel;
static lv_display_t *s_disp;
static uint8_t s_bl_percent;
static uint8_t s_bl_before_sleep = 80;
static bool s_sleeping;

static esp_err_t backlight_init(void)
{
    ledc_timer_config_t timer = {
        .speed_mode = BL_SPEED_MODE,
        .duty_resolution = BL_RES,
        .timer_num = BL_TIMER,
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "ledc timer");
    ledc_channel_config_t ch = {
        .gpio_num = KFB_PIN_LCD_BL,
        .speed_mode = BL_SPEED_MODE,
        .channel = BL_CHANNEL,
        .timer_sel = BL_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    return ledc_channel_config(&ch);
}

static bool s_bl_held;

/* Backlight fully off and the pin latched low. LEDC stops in light sleep and
 * leaves GPIO2 floating, which kept the backlight lit (grey screen) in the
 * first sleep test. gpio_hold_en() keeps the pad at 0 until released. */
static void backlight_off_hold(void)
{
    ledc_stop(BL_SPEED_MODE, BL_CHANNEL, 0);
    gpio_hold_en(KFB_PIN_LCD_BL);
    s_bl_held = true;
    s_bl_percent = 0;
}

void kfb_backlight_set(uint8_t percent)
{
    if (percent > 100) {
        percent = 100;
    }
    if (s_bl_held) {
        gpio_hold_dis(KFB_PIN_LCD_BL);
        s_bl_held = false;
    }
    s_bl_percent = percent;
    ledc_set_duty(BL_SPEED_MODE, BL_CHANNEL, (BL_MAX_DUTY * percent) / 100);
    ledc_update_duty(BL_SPEED_MODE, BL_CHANNEL);
}

uint8_t kfb_backlight_get(void)
{
    return s_bl_percent;
}

esp_err_t kfb_display_init(void)
{
    ESP_RETURN_ON_ERROR(backlight_init(), TAG, "backlight");
    kfb_backlight_set(0); /* keep dark until the first frame is drawn */

    ESP_RETURN_ON_ERROR(kfb_hw_spi_init(), TAG, "spi");

    esp_lcd_panel_io_spi_config_t io_cfg = GC9A01_PANEL_IO_SPI_CONFIG(KFB_PIN_LCD_CS, KFB_PIN_LCD_DC, NULL, NULL);
    io_cfg.pclk_hz = CONFIG_KFB_LCD_PCLK_MHZ * 1000 * 1000;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)KFB_LCD_HOST, &io_cfg, &s_io),
                        TAG, "panel io");

    esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = KFB_PIN_LCD_RST,
#if CONFIG_KFB_LCD_BGR
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
#else
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
#endif
        .bits_per_pixel = 16,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_gc9a01(s_io, &panel_cfg, &s_panel), TAG, "gc9a01");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_panel), TAG, "reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_panel), TAG, "init");
#if CONFIG_KFB_LCD_INVERT
    esp_lcd_panel_invert_color(s_panel, true);
#endif
    esp_lcd_panel_disp_on_off(s_panel, true);

    lvgl_port_cfg_t port_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    port_cfg.task_priority = 5;
    port_cfg.task_stack = 8192;
    port_cfg.task_affinity = 1;  /* UI on core 1 */
    port_cfg.timer_period_ms = 5;
    ESP_RETURN_ON_ERROR(lvgl_port_init(&port_cfg), TAG, "lvgl port");

    lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = s_io,
        .panel_handle = s_panel,
        .buffer_size = KFB_LCD_H_RES * KFB_LCD_DRAW_LINES,
        .double_buffer = true,
        .hres = KFB_LCD_H_RES,
        .vres = KFB_LCD_V_RES,
        .monochrome = false,
        .color_format = LV_COLOR_FORMAT_RGB565,
        .rotation = {
            .swap_xy = false,
#if CONFIG_KFB_LCD_MIRROR_X
            .mirror_x = true,
#else
            .mirror_x = false,
#endif
#if CONFIG_KFB_LCD_MIRROR_Y
            .mirror_y = true,
#else
            .mirror_y = false,
#endif
        },
        .flags = {
            .buff_dma = true,      /* draw buffers in internal DMA RAM */
            .buff_spiram = false,
            .swap_bytes = true,    /* RGB565 byte order for SPI */
        },
    };
    s_disp = lvgl_port_add_disp(&disp_cfg);
    if (!s_disp) {
        return ESP_FAIL;
    }
    /* Light sleep: ESP-IDF switches GPIOs to an isolated (floating) sleep
     * state by default. Floating BL kept the backlight lit (grey screen) and a
     * floating RST/CS can disturb the panel. Keep their active state instead. */
    const gpio_num_t keep[] = {KFB_PIN_LCD_BL, KFB_PIN_LCD_RST, KFB_PIN_LCD_CS, KFB_PIN_LCD_DC,
                               KFB_PIN_LCD_SCLK, KFB_PIN_LCD_MOSI};
    for (size_t i = 0; i < sizeof(keep) / sizeof(keep[0]); i++) {
        gpio_sleep_sel_dis(keep[i]);
    }

    ESP_LOGI(TAG, "GC9A01 ready, SPI %d MHz, 2 x %d-line buffers",
             CONFIG_KFB_LCD_PCLK_MHZ, KFB_LCD_DRAW_LINES);
    return ESP_OK;
}

lv_display_t *kfb_display_get(void)
{
    return s_disp;
}

bool kfb_display_lock(uint32_t timeout_ms)
{
    return lvgl_port_lock(timeout_ms);
}

void kfb_display_unlock(void)
{
    lvgl_port_unlock();
}

static void panel_cmd(uint8_t cmd)
{
    esp_lcd_panel_io_tx_param(s_io, cmd, NULL, 0);
}

esp_err_t kfb_display_sleep(bool sleep)
{
    if (!s_panel || sleep == s_sleeping) {
        return ESP_OK;
    }
    if (sleep) {
        s_bl_before_sleep = s_bl_percent ? s_bl_percent : s_bl_before_sleep;
        backlight_off_hold();
        lvgl_port_stop();
        panel_cmd(LCD_CMD_DISPOFF);
        panel_cmd(LCD_CMD_SLPIN);
        vTaskDelay(pdMS_TO_TICKS(5));
        s_sleeping = true;
    } else {
        panel_cmd(LCD_CMD_SLPOUT);
        vTaskDelay(pdMS_TO_TICKS(120)); /* GC9A01 needs 120 ms after SLPOUT */
        panel_cmd(LCD_CMD_DISPON);
        lvgl_port_resume();
        if (kfb_display_lock(100)) {
            lv_obj_invalidate(lv_screen_active());
            kfb_display_unlock();
        }
        kfb_backlight_set(s_bl_before_sleep);
        s_sleeping = false;
    }
    return ESP_OK;
}

bool kfb_display_is_sleeping(void)
{
    return s_sleeping;
}
