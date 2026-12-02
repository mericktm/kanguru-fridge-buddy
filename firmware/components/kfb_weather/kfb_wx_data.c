#include "kfb_wx_data.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "cJSON.h"

/* ---------------- request ---------------- */

#define CURRENT_VARS "temperature_2m,relative_humidity_2m,apparent_temperature,is_day,precipitation," \
                     "weather_code,pressure_msl,wind_speed_10m,wind_direction_10m,wind_gusts_10m"
#define DAILY_VARS   "weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max," \
                     "sunrise,sunset,uv_index_max"

int kfb_wx_build_url(char *out, size_t cap, const char *base, const kfb_loc_t *loc, const char *apikey)
{
    int n = snprintf(out, cap,
                     "%s/v1/forecast?latitude=%.4f&longitude=%.4f&current=" CURRENT_VARS
                     "&hourly=precipitation_probability&forecast_hours=1&daily=" DAILY_VARS
                     "&forecast_days=%d&timezone=auto&timeformat=unixtime%s%s",
                     base, (double)loc->lat, (double)loc->lon, KFB_WX_DAYS, (apikey && apikey[0]) ? "&apikey=" : "",
                     (apikey && apikey[0]) ? apikey : "");
    return (n < 0 || (size_t)n >= cap) ? -1 : n;
}

/* ---------------- parsing ---------------- */

static bool num(const cJSON *obj, const char *key, double *out)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!cJSON_IsNumber(v)) {
        return false;
    }
    *out = v->valuedouble;
    return true;
}

static float numf(const cJSON *obj, const char *key, float fallback)
{
    double d;
    return num(obj, key, &d) ? (float)d : fallback;
}

static const cJSON *arr(const cJSON *obj, const char *key)
{
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(obj, key);
    return cJSON_IsArray(a) ? a : NULL;
}

static bool arr_num(const cJSON *a, int i, double *out)
{
    const cJSON *v = a ? cJSON_GetArrayItem(a, i) : NULL;
    if (!cJSON_IsNumber(v)) {
        return false;
    }
    *out = v->valuedouble;
    return true;
}

static uint8_t pct(double d)
{
    if (d < 0) {
        return 0;
    }
    return d > 100 ? 100 : (uint8_t)lround(d);
}

bool kfb_wx_parse(const char *json, size_t len, kfb_wx_t *out)
{
    cJSON *root = cJSON_ParseWithLength(json, len);
    if (!root) {
        return false;
    }
    bool ok = false;
    const cJSON *cur = cJSON_GetObjectItemCaseSensitive(root, "current");
    double t, code;
    if (cJSON_IsObject(cur) && num(cur, "temperature_2m", &t) && num(cur, "weather_code", &code)) {
        kfb_wx_now_t *n = &out->now;
        memset(n, 0, sizeof(*n));
        n->temp_c = (float)t;
        n->code = (uint8_t)code;
        n->is_day = numf(cur, "is_day", 1) != 0;
        n->feels_c = numf(cur, "apparent_temperature", n->temp_c);
        n->humidity = pct(numf(cur, "relative_humidity_2m", 0));
        n->wind_kmh = numf(cur, "wind_speed_10m", 0);
        n->wind_dir = (uint16_t)((int)lroundf(numf(cur, "wind_direction_10m", 0)) % 360);
        n->gust_kmh = numf(cur, "wind_gusts_10m", n->wind_kmh);
        n->precip_mm = numf(cur, "precipitation", 0);
        n->pressure_hpa = numf(cur, "pressure_msl", 0);
        n->precip_pct = KFB_WX_UNKNOWN_PCT;
        const cJSON *hourly = cJSON_GetObjectItemCaseSensitive(root, "hourly");
        double p;
        if (arr_num(arr(hourly, "precipitation_probability"), 0, &p)) {
            n->precip_pct = pct(p);
        }

        out->utc_offset_s = (int32_t)numf(root, "utc_offset_seconds", 0);

        const cJSON *daily = cJSON_GetObjectItemCaseSensitive(root, "daily");
        const cJSON *dt = arr(daily, "time"), *dc = arr(daily, "weather_code"), *dmax = arr(daily, "temperature_2m_max"),
                    *dmin = arr(daily, "temperature_2m_min"), *dp = arr(daily, "precipitation_probability_max");
        out->n_days = 0;
        for (int i = 0; i < KFB_WX_DAYS; i++) {
            double tm, c, hi, lo;
            if (!arr_num(dt, i, &tm) || !arr_num(dc, i, &c) || !arr_num(dmax, i, &hi) || !arr_num(dmin, i, &lo)) {
                break;
            }
            kfb_wx_day_t *d = &out->day[out->n_days++];
            d->date = (int64_t)tm;
            d->code = (uint8_t)c;
            d->tmax_c = (float)hi;
            d->tmin_c = (float)lo;
            d->precip_pct = arr_num(dp, i, &p) ? pct(p) : KFB_WX_UNKNOWN_PCT;
        }
        double v;
        out->sunrise = arr_num(arr(daily, "sunrise"), 0, &v) ? (int64_t)v : 0;
        out->sunset = arr_num(arr(daily, "sunset"), 0, &v) ? (int64_t)v : 0;
        out->uv_max = arr_num(arr(daily, "uv_index_max"), 0, &v) ? (float)v : -1.0f;
        ok = true;
    }
    cJSON_Delete(root);
    return ok;
}

bool kfb_wx_parse_ip_location(const char *json, size_t len, kfb_loc_t *out)
{
    cJSON *root = cJSON_ParseWithLength(json, len);
    if (!root) {
        return false;
    }
    double lat, lon;
    bool ok = num(root, "latitude", &lat) && num(root, "longitude", &lon) && !(lat == 0 && lon == 0) &&
              cJSON_GetObjectItemCaseSensitive(root, "error") == NULL;
    if (ok) {
        const cJSON *city = cJSON_GetObjectItemCaseSensitive(root, "city");          /* ipapi.co */
        if (!cJSON_IsString(city)) {
            city = cJSON_GetObjectItemCaseSensitive(root, "cityName");                /* freeipapi */
        }
        memset(out, 0, sizeof(*out));
        snprintf(out->name, sizeof(out->name), "%s",
                 cJSON_IsString(city) && city->valuestring[0] ? city->valuestring : "?");
        out->lat = (float)lat;
        out->lon = (float)lon;
        out->source = KFB_LOC_IP;
    }
    cJSON_Delete(root);
    return ok;
}

/* ---------------- WMO codes ---------------- */

typedef struct {
    uint8_t code;
    uint8_t icon;
    const char *tr, *en;
} code_t;

static const code_t s_codes[] = {
    {0, KFB_WXI_CLEAR, "Güneşli", "Sunny"},
    {1, KFB_WXI_PARTLY, "Az bulutlu", "Mostly clear"},
    {2, KFB_WXI_PARTLY, "Parçalı bulutlu", "Partly cloudy"},
    {3, KFB_WXI_CLOUDY, "Kapalı", "Overcast"},
    {45, KFB_WXI_FOG, "Sisli", "Fog"},
    {48, KFB_WXI_FOG, "Kırağılı sis", "Rime fog"},
    {51, KFB_WXI_DRIZZLE, "Hafif çisenti", "Light drizzle"},
    {53, KFB_WXI_DRIZZLE, "Çisenti", "Drizzle"},
    {55, KFB_WXI_DRIZZLE, "Yoğun çisenti", "Dense drizzle"},
    {56, KFB_WXI_DRIZZLE, "Dondurucu çisenti", "Freezing drizzle"},
    {57, KFB_WXI_DRIZZLE, "Dondurucu çisenti", "Freezing drizzle"},
    {61, KFB_WXI_RAIN, "Hafif yağmur", "Light rain"},
    {63, KFB_WXI_RAIN, "Yağmurlu", "Rain"},
    {65, KFB_WXI_RAIN, "Kuvvetli yağmur", "Heavy rain"},
    {66, KFB_WXI_RAIN, "Dondurucu yağmur", "Freezing rain"},
    {67, KFB_WXI_RAIN, "Dondurucu yağmur", "Freezing rain"},
    {71, KFB_WXI_SNOW, "Hafif kar", "Light snow"},
    {73, KFB_WXI_SNOW, "Karlı", "Snow"},
    {75, KFB_WXI_SNOW, "Yoğun kar", "Heavy snow"},
    {77, KFB_WXI_SNOW, "Kar taneleri", "Snow grains"},
    {80, KFB_WXI_RAIN, "Hafif sağanak", "Light showers"},
    {81, KFB_WXI_RAIN, "Sağanak", "Showers"},
    {82, KFB_WXI_RAIN, "Şiddetli sağanak", "Violent showers"},
    {85, KFB_WXI_SNOW, "Hafif kar sağanağı", "Light snow showers"},
    {86, KFB_WXI_SNOW, "Kar sağanağı", "Snow showers"},
    {95, KFB_WXI_THUNDER, "Gök gürültülü", "Thunderstorm"},
    {96, KFB_WXI_THUNDER, "Dolu ve fırtına", "Thunderstorm, hail"},
    {99, KFB_WXI_THUNDER, "Kuvvetli dolu", "Heavy hail"},
};

static const code_t *find(uint8_t code)
{
    for (size_t i = 0; i < sizeof(s_codes) / sizeof(s_codes[0]); i++) {
        if (s_codes[i].code == code) {
            return &s_codes[i];
        }
    }
    return NULL;
}

const char *kfb_wx_code_text(uint8_t code, bool is_day, bool turkish)
{
    if (code == 0 && !is_day) {
        return turkish ? "Açık" : "Clear";
    }
    const code_t *c = find(code);
    if (!c) {
        return turkish ? "Bilinmiyor" : "Unknown";
    }
    return turkish ? c->tr : c->en;
}

kfb_wx_icon_t kfb_wx_code_icon(uint8_t code)
{
    const code_t *c = find(code);
    return c ? (kfb_wx_icon_t)c->icon : KFB_WXI_CLOUDY;
}

const char *kfb_wx_compass(uint16_t deg, bool turkish)
{
    static const char *const tr[8] = {"K", "KD", "D", "GD", "G", "GB", "B", "KB"};
    static const char *const en[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    int i = ((deg % 360) * 2 + 45) / 90 % 8;
    return turkish ? tr[i] : en[i];
}
