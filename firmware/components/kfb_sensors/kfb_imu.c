#include "kfb_imu.h"

#include <math.h>
#include "board_pins.h"
#include "kfb_hw.h"

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "kfb_imu";

/* QMI8658A registers */
#define REG_WHO_AM_I   0x00
#define REG_REVISION   0x01
#define REG_CTRL1      0x02
#define REG_CTRL2      0x03
#define REG_CTRL3      0x04
#define REG_CTRL5      0x06
#define REG_CTRL7      0x08
#define REG_TEMP_L     0x33
#define REG_RESET      0x60

#define WHO_AM_I_VALUE 0x05
#define RESET_CMD      0xB0

/* CTRL1 bits */
#define CTRL1_ADDR_AI  (1 << 6)   /* register auto-increment */
#define CTRL1_INT2_EN  (1 << 4)
#define CTRL1_INT1_EN  (1 << 3)

/* CTRL2: accel full scale [6:4], ODR [3:0]. 1 = +-4 g, 6 = ~125 Hz */
#define CTRL2_VALUE    ((1 << 4) | 6)
/* CTRL3: gyro full scale [6:4], ODR [3:0]. 5 = +-512 dps */
#define CTRL3_VALUE    ((5 << 4) | 6)
/* CTRL7: aEN | gEN */
#define CTRL7_ENABLE   0x03

#define ACC_LSB_PER_G   8192.0f   /* +-4 g */
#define GYR_LSB_PER_DPS 64.0f     /* +-512 dps */

static i2c_master_dev_handle_t s_dev;
static uint8_t s_addr;
static uint8_t s_rev;
static bool s_ok;

static esp_err_t wr(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};
    return i2c_master_transmit(s_dev, buf, sizeof(buf), 50);
}

static esp_err_t rd(uint8_t reg, uint8_t *buf, size_t len)
{
    return i2c_master_transmit_receive(s_dev, &reg, 1, buf, len, 50);
}

esp_err_t kfb_imu_init(void)
{
    i2c_master_bus_handle_t bus = kfb_hw_i2c_bus();
    ESP_RETURN_ON_FALSE(bus, ESP_ERR_INVALID_STATE, TAG, "I2C not initialised");

    const uint8_t candidates[] = {KFB_ADDR_QMI8658_A, KFB_ADDR_QMI8658_B};
    for (size_t i = 0; i < sizeof(candidates); i++) {
        if (i2c_master_probe(bus, candidates[i], 20) == ESP_OK) {
            s_addr = candidates[i];
            break;
        }
    }
    ESP_RETURN_ON_FALSE(s_addr, ESP_ERR_NOT_FOUND, TAG, "QMI8658 not found at 0x6B/0x6A");

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = s_addr,
        .scl_speed_hz = KFB_I2C_FREQ_HZ,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &dev_cfg, &s_dev), TAG, "add device");

    uint8_t id = 0;
    ESP_RETURN_ON_ERROR(rd(REG_WHO_AM_I, &id, 1), TAG, "who_am_i");
    ESP_RETURN_ON_FALSE(id == WHO_AM_I_VALUE, ESP_ERR_INVALID_RESPONSE, TAG, "unexpected WHO_AM_I 0x%02X", id);

    wr(REG_RESET, RESET_CMD);
    vTaskDelay(pdMS_TO_TICKS(20));
    rd(REG_REVISION, &s_rev, 1);

    ESP_RETURN_ON_ERROR(wr(REG_CTRL1, CTRL1_ADDR_AI | CTRL1_INT1_EN | CTRL1_INT2_EN), TAG, "ctrl1");
    ESP_RETURN_ON_ERROR(wr(REG_CTRL2, CTRL2_VALUE), TAG, "ctrl2");
    ESP_RETURN_ON_ERROR(wr(REG_CTRL3, CTRL3_VALUE), TAG, "ctrl3");
    ESP_RETURN_ON_ERROR(wr(REG_CTRL5, 0x00), TAG, "ctrl5");
    ESP_RETURN_ON_ERROR(wr(REG_CTRL7, CTRL7_ENABLE), TAG, "ctrl7");
    vTaskDelay(pdMS_TO_TICKS(30));

    s_ok = true;
    ESP_LOGI(TAG, "QMI8658 at 0x%02X, revision 0x%02X", s_addr, s_rev);
    return ESP_OK;
}

bool kfb_imu_ok(void)
{
    return s_ok;
}

uint8_t kfb_imu_address(void)
{
    return s_addr;
}

uint8_t kfb_imu_revision(void)
{
    return s_rev;
}

esp_err_t kfb_imu_read(kfb_imu_sample_t *out)
{
    if (!s_ok) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t b[14]; /* TEMP_L .. GZ_H */
    ESP_RETURN_ON_ERROR(rd(REG_TEMP_L, b, sizeof(b)), TAG, "read");

    int16_t t = (int16_t)(b[1] << 8 | b[0]);
    int16_t ax = (int16_t)(b[3] << 8 | b[2]);
    int16_t ay = (int16_t)(b[5] << 8 | b[4]);
    int16_t az = (int16_t)(b[7] << 8 | b[6]);
    int16_t gx = (int16_t)(b[9] << 8 | b[8]);
    int16_t gy = (int16_t)(b[11] << 8 | b[10]);
    int16_t gz = (int16_t)(b[13] << 8 | b[12]);

    out->temp_c = t / 256.0f;
    out->ax = ax / ACC_LSB_PER_G;
    out->ay = ay / ACC_LSB_PER_G;
    out->az = az / ACC_LSB_PER_G;
    out->gx = gx / GYR_LSB_PER_DPS;
    out->gy = gy / GYR_LSB_PER_DPS;
    out->gz = gz / GYR_LSB_PER_DPS;
    return ESP_OK;
}

void kfb_imu_roll_pitch(const kfb_imu_sample_t *s, float *roll_deg, float *pitch_deg)
{
    const float rad2deg = 57.2957795f;
    *roll_deg = atan2f(s->ay, s->az) * rad2deg;
    *pitch_deg = atan2f(-s->ax, sqrtf(s->ay * s->ay + s->az * s->az)) * rad2deg;
}

esp_err_t kfb_imu_set_enabled(bool enabled)
{
    if (!s_dev) {
        return ESP_ERR_INVALID_STATE;
    }
    return wr(REG_CTRL7, enabled ? CTRL7_ENABLE : 0x00);
}

/* ---------------- Interrupt wiring checks ---------------- */

static void pins_as_inputs(void)
{
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << KFB_PIN_IMU_INT1) | (1ULL << KFB_PIN_IMU_INT2),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);
}

/* True if something external holds the pin against both internal pulls.
 * Majority of 5 samples to ignore short data-ready pulses. */
static bool pin_driven(gpio_num_t pin)
{
    int same = 0;
    for (int i = 0; i < 5; i++) {
        gpio_set_pull_mode(pin, GPIO_PULLUP_ONLY);
        esp_rom_delay_us(300);
        int up = gpio_get_level(pin);
        gpio_set_pull_mode(pin, GPIO_PULLDOWN_ONLY);
        esp_rom_delay_us(300);
        int down = gpio_get_level(pin);
        if (up == down) {
            same++;
        }
    }
    gpio_set_pull_mode(pin, GPIO_FLOATING);
    return same >= 3;
}

esp_err_t kfb_imu_pin_probe(kfb_imu_pin_report_t *out)
{
    if (!s_dev) {
        return ESP_ERR_INVALID_STATE;
    }
    pins_as_inputs();

    ESP_RETURN_ON_ERROR(wr(REG_CTRL1, CTRL1_ADDR_AI), TAG, "ctrl1");
    vTaskDelay(pdMS_TO_TICKS(5));
    out->idle_driven_gpio3 = pin_driven(GPIO_NUM_3);
    out->idle_driven_gpio4 = pin_driven(GPIO_NUM_4);

    ESP_RETURN_ON_ERROR(wr(REG_CTRL1, CTRL1_ADDR_AI | CTRL1_INT1_EN), TAG, "ctrl1");
    vTaskDelay(pdMS_TO_TICKS(5));
    out->int1_drives_gpio3 = pin_driven(GPIO_NUM_3);
    out->int1_drives_gpio4 = pin_driven(GPIO_NUM_4);

    ESP_RETURN_ON_ERROR(wr(REG_CTRL1, CTRL1_ADDR_AI | CTRL1_INT2_EN), TAG, "ctrl1");
    vTaskDelay(pdMS_TO_TICKS(5));
    out->int2_drives_gpio3 = pin_driven(GPIO_NUM_3);
    out->int2_drives_gpio4 = pin_driven(GPIO_NUM_4);

    return wr(REG_CTRL1, CTRL1_ADDR_AI | CTRL1_INT1_EN | CTRL1_INT2_EN);
}

static volatile uint32_t s_edges3, s_edges4;

static void IRAM_ATTR edge_isr(void *arg)
{
    if ((int)(intptr_t)arg == 3) {
        s_edges3++;
    } else {
        s_edges4++;
    }
}

esp_err_t kfb_imu_edge_count(uint32_t duration_ms, uint32_t *edges_gpio3, uint32_t *edges_gpio4)
{
    if (!s_dev) {
        return ESP_ERR_INVALID_STATE;
    }
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << GPIO_NUM_3) | (1ULL << GPIO_NUM_4),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_ANYEDGE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&cfg), TAG, "gpio");
    ESP_RETURN_ON_ERROR(kfb_hw_gpio_isr_init(), TAG, "isr service");
    s_edges3 = s_edges4 = 0;
    gpio_isr_handler_add(GPIO_NUM_3, edge_isr, (void *)3);
    gpio_isr_handler_add(GPIO_NUM_4, edge_isr, (void *)4);
    vTaskDelay(pdMS_TO_TICKS(duration_ms));
    gpio_isr_handler_remove(GPIO_NUM_3);
    gpio_isr_handler_remove(GPIO_NUM_4);
    pins_as_inputs();
    *edges_gpio3 = s_edges3;
    *edges_gpio4 = s_edges4;
    return ESP_OK;
}
