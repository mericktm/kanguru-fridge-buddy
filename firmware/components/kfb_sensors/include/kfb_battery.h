#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Battery voltage on GPIO1 (ADC1_CH0) through a 200k/100k divider.
 * Phase 1 reports voltage only. Percentage needs a discharge curve that is
 * recorded with `bat log on` and turned into a table in phase 2. */

esp_err_t kfb_battery_init(void);

/* 32-sample average, calibrated, multiplied by the divider and the user
 * correction factor. Returns millivolts at the battery, 0 on error. */
uint32_t kfb_battery_read_mv(void);

/* PROVISIONAL: generic single-cell LiPo resting-voltage curve, not yet
 * calibrated on this device (needs the discharge log). Returns 0..100, or
 * -1 when the voltage is outside 2.5..4.5 V (no battery / bad reading). */
int kfb_battery_percent(uint32_t mv);

/* Stores a correction so that the current reading equals actual_mv
 * (measured with a multimeter at the battery connector). */
esp_err_t kfb_battery_calibrate(uint32_t actual_mv);
float kfb_battery_correction(void);
bool kfb_battery_adc_calibrated(void);

/* Phase-1 charging heuristic: voltage rose by >= 15 mV over the last
 * 5 one-minute samples. Slow and unreliable near full charge: this is an
 * experiment to measure, not a feature. Call once per minute. */
bool kfb_battery_trend_push(uint32_t mv);

/* CSV log at /data/batlog.csv: uptime_s,epoch,mv (one line per minute). */
esp_err_t kfb_battery_log_enable(bool on);
bool kfb_battery_log_enabled(void);
esp_err_t kfb_battery_log_append(uint32_t mv);
esp_err_t kfb_battery_log_clear(void);

#ifdef __cplusplus
}
#endif
