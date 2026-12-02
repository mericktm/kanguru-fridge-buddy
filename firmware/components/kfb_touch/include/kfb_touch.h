#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* CST816S on the shared I2C bus.
 *
 * The chip enters its own standby after a few seconds without touch and
 * then stops answering on I2C until it is touched again. To avoid error
 * spam and wasted bus time, the controller is only read while its INT line
 * (GPIO5) is active or was active in the last 80 ms.
 *
 * Gestures are NOT taken from the chip: phase 3 recognises them in software
 * from these raw points (start position is needed for edge swipes). */

typedef struct {
    bool pressed;
    int16_t x;
    int16_t y;
    uint32_t press_count;     /* rising edges since boot */
    uint32_t int_count;       /* INT falling edges since boot */
    uint32_t read_errors;     /* I2C read failures while INT was active */
} kfb_touch_state_t;

/* disp may be NULL: then no LVGL input device is created (raw mode only). */
esp_err_t kfb_touch_init(lv_display_t *disp);
void kfb_touch_get(kfb_touch_state_t *out);

/* Light sleep: arm GPIO5 as a wake-up source (ISR disabled while armed).
 * Returns the INT level at arming time (1 = idle, 0 = would wake at once),
 * or -1 if touch is not initialised. Call kfb_touch_sleep_resume() after wake. */
int kfb_touch_sleep_prepare(void);
void kfb_touch_sleep_resume(void);

/* Power manager: INT edges since boot (also counted while LVGL is stopped),
 * the time of the last one (esp_timer us), and "ignore the touch in
 * progress" for the touch that wakes or un-dims the screen: it reports
 * released until the finger is lifted. */
uint32_t kfb_touch_int_events(void);
int64_t kfb_touch_last_activity_us(void);
void kfb_touch_swallow_current(void);

/* Polls the controller once (used by the console when LVGL is not running). */
esp_err_t kfb_touch_poll(kfb_touch_state_t *out);

#ifdef __cplusplus
}
#endif
