#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* QMI8658A 6-axis IMU on the shared I2C bus.
 * Phase 1 configuration: accel +-4 g, gyro +-512 dps, ~125 Hz ODR. */

typedef struct {
    float ax, ay, az;   /* g */
    float gx, gy, gz;   /* deg/s */
    float temp_c;
} kfb_imu_sample_t;

esp_err_t kfb_imu_init(void);
bool kfb_imu_ok(void);
uint8_t kfb_imu_address(void);
uint8_t kfb_imu_revision(void);

esp_err_t kfb_imu_read(kfb_imu_sample_t *out);
void kfb_imu_roll_pitch(const kfb_imu_sample_t *s, float *roll_deg, float *pitch_deg);

/* Accel + gyro on/off (off before sleep-current measurements). */
esp_err_t kfb_imu_set_enabled(bool enabled);

/* Which GPIO is each interrupt line wired to?
 * Each INTx output is enabled alone; a pin counts as "driven" when its level
 * does not follow the internal pull-up/pull-down. Independent of data-ready
 * timing, so it works with the sensor running or idle. */
typedef struct {
    bool idle_driven_gpio3;   /* driven with both INT outputs disabled (should be false) */
    bool idle_driven_gpio4;
    bool int1_drives_gpio3;
    bool int1_drives_gpio4;
    bool int2_drives_gpio3;
    bool int2_drives_gpio4;
} kfb_imu_pin_report_t;

esp_err_t kfb_imu_pin_probe(kfb_imu_pin_report_t *out);

/* Counts edges on GPIO3 and GPIO4 for duration_ms while the sensor runs. */
esp_err_t kfb_imu_edge_count(uint32_t duration_ms, uint32_t *edges_gpio3, uint32_t *edges_gpio4);

#ifdef __cplusplus
}
#endif
