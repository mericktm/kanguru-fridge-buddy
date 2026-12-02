#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include "kfb_storage.h"
#include "kfb_display.h"
int64_t g_fake_us;
int64_t esp_timer_get_time(void) { return g_fake_us; }
esp_err_t kfb_nvs_get_str(const char *ns, const char *key, char *out, size_t cap) { (void)ns;(void)key;(void)out;(void)cap; return ESP_ERR_NOT_FOUND; }
esp_err_t kfb_nvs_set_str(const char *ns, const char *key, const char *value) { (void)ns;(void)key;(void)value; return ESP_OK; }
esp_err_t kfb_nvs_get_u32(const char *ns, const char *key, uint32_t *out) { (void)ns;(void)key;(void)out; return ESP_ERR_NOT_FOUND; }
esp_err_t kfb_nvs_set_u32(const char *ns, const char *key, uint32_t value) { (void)ns;(void)key;(void)value; return ESP_OK; }
bool g_sleeping;
bool kfb_display_is_sleeping(void) { return g_sleeping; }
