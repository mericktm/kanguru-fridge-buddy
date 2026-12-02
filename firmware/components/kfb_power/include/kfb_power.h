#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "kfb_power_math.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Power manager (product spec 9): screen dim/off, light sleep, Wi-Fi off
 * while dark, battery levels, charging screen, protective deep sleep.
 *
 *   0-25 s  normal          touch: back to normal (the touch is not an input)
 *   25 s    dimmed
 *   30 s    screen off      (10 s at critical battery)
 *   off     Wi-Fi off, IMU off, LVGL stopped; on battery the chip goes into
 *           light sleep and wakes for a touch, a running countdown /
 *           pomodoro (its notification waits for the screen), the serial
 *           console, or every 15 min for housekeeping. On USB power it stays
 *           awake with the screen off (console, no battery to save).
 *
 * Runs in its own task on core 0. */

esp_err_t kfb_power_start(void);

/* Early boot, after the display is up: if the device slept to protect an
 * empty battery and still has no USB power, show a short message and sleep
 * again. Returns only when it is fine to continue. */
void kfb_power_boot_guard(bool display_ok);

typedef struct {
    kfb_screen_t screen;
    kfb_bat_level_t level;
    kfb_charge_t charge;
    int percent;               /* -1 unknown; provisional curve */
    uint32_t idle_ms;
    uint32_t light_sleeps;     /* since boot */
    uint64_t light_sleep_ms;   /* total time in light sleep */
    bool hold;                 /* something keeps the screen on */
    bool usb_raw;
} kfb_power_status_t;

void kfb_power_get(kfb_power_status_t *out);
bool kfb_power_screen_off(void);
void kfb_power_wake(void);                  /* console, tests */
void kfb_power_off_now(void);               /* console: screen off now */

/* Settings (NVS kfb_cfg). */
/* Battery calibration: offset added to the ADC reading (mV). Set by itself
 * at the first full charge, or from a multimeter reading (console
 * `power cal <mV>`). */
int kfb_power_cal(bool *set);
esp_err_t kfb_power_cal_measured(uint32_t measured_mv);
void kfb_power_cal_reset(void);
/* Screen timeout (Settings): one of kfb_screen_timeouts_s, 0 = never (USB only). */
uint32_t kfb_power_screen_timeout(void);
bool kfb_power_set_screen_timeout(uint32_t seconds);
bool kfb_power_charge_keep_on(void);        /* screen stays on (dimmed) while charging */
void kfb_power_set_charge_keep_on(bool on);
bool kfb_power_light_sleep_enabled(void);   /* console switch for development, default on */
void kfb_power_set_light_sleep(bool on);
/* USB power sensing on UART RX (default on). Off: always treated as on
 * battery (no charging screen), for boards where the bridge is powered
 * from the battery rail. */
bool kfb_power_usb_sense_enabled(void);
void kfb_power_set_usb_sense(bool on);
/* Console: keep the screen on for this long (0 = release). */
void kfb_power_hold_for(uint32_t seconds);
/* Keep the CPU out of light sleep for a few seconds; the screen stays as it
 * is (background work such as a log write). */
void kfb_power_stay_awake_for(uint32_t seconds);

/* Charging screen (kfb_charge_screen.c, LVGL task / lock held). */
void kfb_charge_screen_show(void);
void kfb_charge_screen_hide(void);          /* back home if it is showing */
bool kfb_charge_screen_showing(void);

#ifdef __cplusplus
}
#endif
