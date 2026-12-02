#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_event.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------- Event bus ----------------
 * A dedicated esp_event loop ("kfb_bus") on core 0. Services publish,
 * UI and apps subscribe. Handlers must be short and must not block. */
ESP_EVENT_DECLARE_BASE(KFB_EVENT);

typedef enum {
    KFB_EV_BATTERY = 0,      /* data: kfb_ev_battery_t */
    KFB_EV_WIFI_STATE,       /* data: bool connected */
    KFB_EV_TIME_SYNCED,      /* no data */
    KFB_EV_DATA_UPDATED,     /* data: const char source[16] (later phases) */
} kfb_event_id_t;

typedef struct {
    uint32_t millivolts;
} kfb_ev_battery_t;

esp_err_t kfb_core_init(void);
esp_event_loop_handle_t kfb_bus(void);
esp_err_t kfb_post(int32_t id, const void *data, size_t len);

/* ---------------- Shared status ----------------
 * Small, copy-by-value snapshot of device state. Writers use
 * kfb_status_write(); readers take a full copy with kfb_status_get(). */
typedef struct {
    bool storage_ok;
    bool display_ok;
    bool touch_ok;
    bool imu_ok;
    bool battery_ok;
    bool net_ok;

    uint32_t bat_mv;          /* calibrated battery voltage */
    bool bat_rising;          /* phase-1 charging heuristic */
    bool bat_known;           /* bat_pct is valid (set by kfb_power) */
    int8_t bat_pct;           /* shown battery %: smoothed, with hysteresis */
    bool bat_charging;        /* USB power and not full (estimate) */

    float roll_deg;
    float pitch_deg;
    float ax, ay, az;         /* raw acceleration, g (50 Hz; spirit level) */

    bool wifi_connected;
    int8_t wifi_rssi;
    bool time_valid;
} kfb_status_t;

void kfb_status_get(kfb_status_t *out);

typedef void (*kfb_status_writer_t)(kfb_status_t *s, void *arg);
/* fn runs inside a critical section: keep it tiny, no blocking, no logging. */
void kfb_status_write(kfb_status_writer_t fn, void *arg);

/* ---------------- Boot health ---------------- */
const char *kfb_core_reset_reason_str(void);
uint32_t kfb_core_abnormal_resets(void);

/* Called once the system has run 60 s without trouble: clears the
 * abnormal-reset counter and confirms a pending OTA image. */
void kfb_core_mark_stable(void);

#ifdef __cplusplus
}
#endif
