#include "kfb_touch.h"

#include "board_pins.h"
#include "kfb_display.h"
#include "kfb_gesture.h"
#include "kfb_hw.h"

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch_cst816s.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

static const char *TAG = "kfb_touch";

#define INT_HOLD_US 80000 /* keep reading for 80 ms after the last INT edge */

static esp_lcd_touch_handle_t s_tp;
static volatile int64_t s_last_int_us;
static volatile uint32_t s_int_count;

static kfb_touch_state_t s_state;
static volatile bool s_swallow;   /* the touch that woke the screen: not an input */
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static void IRAM_ATTR tp_int_isr(void *arg)
{
    (void)arg;
    s_last_int_us = esp_timer_get_time();
    s_int_count++;
}

static bool int_active(void)
{
    return gpio_get_level(KFB_PIN_TP_INT) == 0 ||
           (esp_timer_get_time() - s_last_int_us) < INT_HOLD_US;
}

/* Reads the controller if INT says there is something to read. */
static void sample(void)
{
    bool pressed = false;
    uint16_t x = 0, y = 0;
    uint8_t count = 0;
    bool err = false;

    if (int_active()) {
        if (esp_lcd_touch_read_data(s_tp) == ESP_OK) {
            /* Deprecated in newer esp_lcd_touch; replacement is esp_lcd_touch_get_data().
             * Kept until the new call is built and the touch test is repeated. */
            pressed = esp_lcd_touch_get_coordinates(s_tp, &x, &y, NULL, &count, 1) && count > 0;
        } else {
            err = true;
        }
    }

    if (s_swallow) {
        if (!pressed && !int_active()) {
            s_swallow = false;   /* finger lifted: input works again */
        }
        pressed = false;
    }

    portENTER_CRITICAL(&s_mux);
    if (pressed && !s_state.pressed) {
        s_state.press_count++;
    }
    s_state.pressed = pressed;
    if (pressed) {
        s_state.x = (int16_t)x;
        s_state.y = (int16_t)y;
    }
    s_state.int_count = s_int_count;
    if (err) {
        s_state.read_errors++;
    }
    int16_t gx = s_state.x, gy = s_state.y;
    portEXIT_CRITICAL(&s_mux);

    kfb_gesture_feed(pressed, gx, gy, (uint32_t)(esp_timer_get_time() / 1000));
}

/* LVGL input device callback: runs in the LVGL task. */
static void indev_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    sample();
    kfb_touch_state_t st;
    kfb_touch_get(&st);
    data->point.x = st.x; /* LVGL expects the last point also on release */
    data->point.y = st.y;
    data->state = st.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

esp_err_t kfb_touch_init(lv_display_t *disp)
{
    i2c_master_bus_handle_t bus = kfb_hw_i2c_bus();
    ESP_RETURN_ON_FALSE(bus, ESP_ERR_INVALID_STATE, TAG, "I2C not initialised");

    esp_lcd_panel_io_handle_t io = NULL;
    esp_lcd_panel_io_i2c_config_t io_cfg = ESP_LCD_TOUCH_IO_I2C_CST816S_CONFIG();
    io_cfg.scl_speed_hz = KFB_I2C_FREQ_HZ;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(bus, &io_cfg, &io), TAG, "touch io");

    esp_lcd_touch_config_t cfg = {
        .x_max = KFB_LCD_H_RES,
        .y_max = KFB_LCD_V_RES,
        .rst_gpio_num = KFB_PIN_TP_RST,
        .int_gpio_num = GPIO_NUM_NC, /* INT handled here, see header */
        .levels = {
            .reset = 0,
            .interrupt = 0,
        },
        .flags = {
#if CONFIG_KFB_TOUCH_SWAP_XY
            .swap_xy = 1,
#else
            .swap_xy = 0,
#endif
#if CONFIG_KFB_TOUCH_MIRROR_X
            .mirror_x = 1,
#else
            .mirror_x = 0,
#endif
#if CONFIG_KFB_TOUCH_MIRROR_Y
            .mirror_y = 1,
#else
            .mirror_y = 0,
#endif
        },
    };
    ESP_RETURN_ON_ERROR(esp_lcd_touch_new_i2c_cst816s(io, &cfg, &s_tp), TAG, "cst816s");

    gpio_config_t int_cfg = {
        .pin_bit_mask = 1ULL << KFB_PIN_TP_INT,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&int_cfg), TAG, "int gpio");
    /* Keep INT (wake source, pulled up) and RST (held high) as configured
     * during light sleep instead of the default isolated state. */
    gpio_sleep_sel_dis(KFB_PIN_TP_INT);
    gpio_sleep_sel_dis(KFB_PIN_TP_RST);

    ESP_RETURN_ON_ERROR(kfb_hw_gpio_isr_init(), TAG, "isr service");
    ESP_RETURN_ON_ERROR(gpio_isr_handler_add(KFB_PIN_TP_INT, tp_int_isr, NULL), TAG, "int isr");

    if (disp) {
        if (!kfb_display_lock(1000)) {
            return ESP_ERR_TIMEOUT;
        }
        lv_indev_t *indev = lv_indev_create();
        lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(indev, indev_read_cb);
        lv_indev_set_display(indev, disp);
        kfb_display_unlock();
    }
    ESP_LOGI(TAG, "CST816S ready (INT=%d RST=%d)", KFB_PIN_TP_INT, KFB_PIN_TP_RST);
    return ESP_OK;
}

void kfb_touch_get(kfb_touch_state_t *out)
{
    portENTER_CRITICAL(&s_mux);
    *out = s_state;
    portEXIT_CRITICAL(&s_mux);
}

int kfb_touch_sleep_prepare(void)
{
    if (!s_tp) {
        return -1;
    }
    /* gpio_wakeup_enable() switches the pin to a LOW-LEVEL interrupt. With the
     * ISR still enabled, a low INT line would fire it continuously (interrupt
     * storm) instead of waking the chip. Disable the ISR first; light-sleep
     * GPIO wake-up does not need it. */
    gpio_intr_disable(KFB_PIN_TP_INT);
    gpio_wakeup_enable(KFB_PIN_TP_INT, GPIO_INTR_LOW_LEVEL);
    return gpio_get_level(KFB_PIN_TP_INT);
}

void kfb_touch_sleep_resume(void)
{
    if (!s_tp) {
        return;
    }
    gpio_wakeup_disable(KFB_PIN_TP_INT);
    gpio_set_intr_type(KFB_PIN_TP_INT, GPIO_INTR_NEGEDGE);
    gpio_intr_enable(KFB_PIN_TP_INT);
}

uint32_t kfb_touch_int_events(void)
{
    return s_int_count;
}

int64_t kfb_touch_last_activity_us(void)
{
    return s_last_int_us;
}

void kfb_touch_swallow_current(void)
{
    s_swallow = true;
}

esp_err_t kfb_touch_poll(kfb_touch_state_t *out)
{
    if (!s_tp) {
        return ESP_ERR_INVALID_STATE;
    }
    sample();
    kfb_touch_get(out);
    return ESP_OK;
}
