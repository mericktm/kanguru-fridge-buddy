#include "kfb_battery.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include "board_pins.h"
#include "kfb_storage.h"

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "kfb_battery";

#define BAT_UNIT     ADC_UNIT_1
#define BAT_CHANNEL  ADC_CHANNEL_0   /* GPIO1 */
#define BAT_ATTEN    ADC_ATTEN_DB_12
#define BAT_SAMPLES  32

#define CAL_NS       "kfb_cal"
#define CAL_KEY      "bat_k"          /* correction x 1e6 */
#define LOG_NS       "kfb_cfg"
#define LOG_KEY      "bat_log"
#define LOG_PATH     KFB_FS_BASE "/batlog.csv"

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static bool s_cali_ok;
static float s_k = 1.0f;
static bool s_log_on;

#define TREND_LEN 5
static uint32_t s_trend[TREND_LEN];
static int s_trend_n;

esp_err_t kfb_battery_init(void)
{
    adc_oneshot_unit_init_cfg_t unit_cfg = {
        .unit_id = BAT_UNIT,
    };
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&unit_cfg, &s_adc), TAG, "adc unit");

    adc_oneshot_chan_cfg_t ch_cfg = {
        .atten = BAT_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_RETURN_ON_ERROR(adc_oneshot_config_channel(s_adc, BAT_CHANNEL, &ch_cfg), TAG, "adc channel");

    adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = BAT_UNIT,
        .chan = BAT_CHANNEL,
        .atten = BAT_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    s_cali_ok = adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali) == ESP_OK;
    if (!s_cali_ok) {
        ESP_LOGW(TAG, "ADC eFuse calibration unavailable, using raw scale");
    }

    uint32_t k = 0;
    if (kfb_nvs_get_u32(CAL_NS, CAL_KEY, &k) == ESP_OK && k > 500000 && k < 1500000) {
        s_k = k / 1000000.0f;
    }
    uint32_t log_on = 0;
    if (kfb_nvs_get_u32(LOG_NS, LOG_KEY, &log_on) == ESP_OK) {
        s_log_on = log_on != 0;
    }
    ESP_LOGI(TAG, "battery ADC ready, correction %.4f, log %s", s_k, s_log_on ? "on" : "off");
    return ESP_OK;
}

static uint32_t read_pin_mv(void)
{
    int64_t sum = 0;
    int good = 0;
    for (int i = 0; i < BAT_SAMPLES; i++) {
        int raw = 0;
        if (adc_oneshot_read(s_adc, BAT_CHANNEL, &raw) != ESP_OK) {
            continue;
        }
        int mv = 0;
        if (s_cali_ok) {
            if (adc_cali_raw_to_voltage(s_cali, raw, &mv) != ESP_OK) {
                continue;
            }
        } else {
            mv = raw * 3300 / 4095;
        }
        sum += mv;
        good++;
    }
    return good ? (uint32_t)(sum / good) : 0;
}

uint32_t kfb_battery_read_mv(void)
{
    if (!s_adc) {
        return 0;
    }
    uint32_t pin_mv = read_pin_mv();
    return (uint32_t)(pin_mv * KFB_BAT_DIVIDER * s_k + 0.5f);
}

esp_err_t kfb_battery_calibrate(uint32_t actual_mv)
{
    uint32_t pin_mv = read_pin_mv();
    ESP_RETURN_ON_FALSE(pin_mv > 0, ESP_FAIL, TAG, "no reading");
    float k = actual_mv / (pin_mv * KFB_BAT_DIVIDER);
    ESP_RETURN_ON_FALSE(k > 0.5f && k < 1.5f, ESP_ERR_INVALID_ARG, TAG, "correction %.3f out of range", k);
    s_k = k;
    return kfb_nvs_set_u32(CAL_NS, CAL_KEY, (uint32_t)(k * 1000000.0f));
}

float kfb_battery_correction(void)
{
    return s_k;
}

bool kfb_battery_adc_calibrated(void)
{
    return s_cali_ok;
}

/* Generic LiPo open-circuit curve (mV -> %). Replace with the measured
 * curve from /data/batlog.csv once a full discharge has been logged. */
static const struct {
    uint16_t mv;
    uint8_t pct;
} s_curve[] = {
    {4200, 100}, {4150, 95}, {4110, 90}, {4080, 85}, {4020, 80}, {3980, 75}, {3950, 70},
    {3910, 65}, {3870, 60}, {3850, 55}, {3840, 50}, {3820, 45}, {3800, 40}, {3790, 35},
    {3770, 30}, {3750, 25}, {3730, 20}, {3710, 15}, {3690, 10}, {3610, 5}, {3270, 0},
};

int kfb_battery_percent(uint32_t mv)
{
    if (mv < 2500 || mv > 4500) {
        return -1;
    }
    const int n = sizeof(s_curve) / sizeof(s_curve[0]);
    if (mv >= s_curve[0].mv) {
        return 100;
    }
    if (mv <= s_curve[n - 1].mv) {
        return 0;
    }
    for (int i = 1; i < n; i++) {
        if (mv >= s_curve[i].mv) {
            int dv = s_curve[i - 1].mv - s_curve[i].mv;
            int dp = s_curve[i - 1].pct - s_curve[i].pct;
            return s_curve[i].pct + (int)((mv - s_curve[i].mv) * dp + dv / 2) / dv;
        }
    }
    return 0;
}

bool kfb_battery_trend_push(uint32_t mv)
{
    if (s_trend_n < TREND_LEN) {
        s_trend[s_trend_n++] = mv;
    } else {
        memmove(&s_trend[0], &s_trend[1], (TREND_LEN - 1) * sizeof(s_trend[0]));
        s_trend[TREND_LEN - 1] = mv;
    }
    return s_trend_n == TREND_LEN && s_trend[TREND_LEN - 1] >= s_trend[0] + 15;
}

esp_err_t kfb_battery_log_enable(bool on)
{
    s_log_on = on;
    return kfb_nvs_set_u32(LOG_NS, LOG_KEY, on ? 1 : 0);
}

bool kfb_battery_log_enabled(void)
{
    return s_log_on;
}

esp_err_t kfb_battery_log_append(uint32_t mv)
{
    if (!kfb_fs_mounted()) {
        return ESP_ERR_INVALID_STATE;
    }
    FILE *f = fopen(LOG_PATH, "a");
    if (!f) {
        return ESP_FAIL;
    }
    fprintf(f, "%lld,%lld,%lu\n",
            (long long)(esp_timer_get_time() / 1000000),
            (long long)time(NULL),
            (unsigned long)mv);
    fclose(f);
    return ESP_OK;
}

esp_err_t kfb_battery_log_clear(void)
{
    remove(LOG_PATH);
    return ESP_OK;
}
