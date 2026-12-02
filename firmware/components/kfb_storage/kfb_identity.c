#include "kfb_storage.h"

#include <stdio.h>
#include <string.h>
#include "esp_check.h"
#include "esp_log.h"
#include "esp_mac.h"

static const char *TAG = "kfb_identity";

#define ID_NS  "kfb_id"
#define ID_KEY "serial"

static char s_serial[24] = "KFB-0000-000000";

/* __DATE__ is "Mmm dd yyyy": the year is the last four characters. */
static void build_year(char out[5])
{
    const char *d = __DATE__;
    memcpy(out, d + 7, 4);
    out[4] = '\0';
}

esp_err_t kfb_identity_init(void)
{
    char stored[sizeof(s_serial)];
    if (kfb_nvs_get_str(ID_NS, ID_KEY, stored, sizeof(stored)) == ESP_OK && stored[0] == 'K') {
        strlcpy(s_serial, stored, sizeof(s_serial));
        ESP_LOGI(TAG, "serial %s", s_serial);
        return ESP_OK;
    }

    uint8_t mac[6] = {0};
    ESP_RETURN_ON_ERROR(esp_efuse_mac_get_default(mac), TAG, "read MAC");
    char year[5];
    build_year(year);
    snprintf(s_serial, sizeof(s_serial), "KFB-%s-%02X%02X%02X", year, mac[3], mac[4], mac[5]);

    ESP_RETURN_ON_ERROR(kfb_nvs_set_str(ID_NS, ID_KEY, s_serial), TAG, "store serial");
    ESP_LOGI(TAG, "serial generated: %s", s_serial);
    return ESP_OK;
}

const char *kfb_serial(void)
{
    return s_serial;
}
