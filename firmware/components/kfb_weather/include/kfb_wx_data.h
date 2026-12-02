#pragma once

/* Weather data model, Open-Meteo parsing and WMO code texts.
 * Pure C + cJSON: no ESP-IDF, tested on the host (tests/host/test_weather.c). */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KFB_WX_DAYS 5
#define KFB_WX_UNKNOWN_PCT 255

typedef enum {
    KFB_LOC_DEFAULT = 0,   /* Hatay / Erzin */
    KFB_LOC_LIST,          /* picked from the built-in city list */
    KFB_LOC_IP,            /* approximate, from the public IP */
    KFB_LOC_MANUAL,        /* coordinates given on the console / panel */
} kfb_loc_source_t;

typedef struct {
    char name[32];
    float lat, lon;
    uint8_t source;        /* kfb_loc_source_t */
} kfb_loc_t;

typedef struct {
    uint8_t code;          /* WMO weather code */
    bool is_day;
    float temp_c;
    float feels_c;
    uint8_t humidity;      /* % */
    float wind_kmh;
    uint16_t wind_dir;     /* degrees, where the wind comes from */
    float gust_kmh;
    float precip_mm;       /* current interval */
    uint8_t precip_pct;    /* this hour; KFB_WX_UNKNOWN_PCT if missing */
    float pressure_hpa;    /* mean sea level */
} kfb_wx_now_t;

typedef struct {
    int64_t date;          /* local midnight as a unix time (Open-Meteo, timezone=auto) */
    uint8_t code;
    float tmax_c, tmin_c;
    uint8_t precip_pct;    /* daily maximum; KFB_WX_UNKNOWN_PCT if missing */
} kfb_wx_day_t;

typedef struct {
    kfb_loc_t loc;         /* the location this data belongs to */
    int64_t fetched_at;    /* device clock, unix time */
    int32_t utc_offset_s;  /* of the location */
    kfb_wx_now_t now;
    uint8_t n_days;
    kfb_wx_day_t day[KFB_WX_DAYS];
    int64_t sunrise, sunset;   /* today, unix time */
    float uv_max;              /* today; < 0 if missing */
} kfb_wx_t;

/* Request URL for loc. base is e.g. "https://api.open-meteo.com"; apikey is
 * appended only when non-empty (paid customer API). Returns the length or -1
 * if cap is too small. */
int kfb_wx_build_url(char *out, size_t cap, const char *base, const kfb_loc_t *loc, const char *apikey);

/* Parses an Open-Meteo /v1/forecast response (timeformat=unixtime).
 * Fills everything except loc and fetched_at. Returns false if the
 * mandatory current block is missing. */
bool kfb_wx_parse(const char *json, size_t len, kfb_wx_t *out);

/* Parses an IP location response from ipapi.co or freeipapi.com. */
bool kfb_wx_parse_ip_location(const char *json, size_t len, kfb_loc_t *out);

/* Condition text for a WMO code (day/night only changes "clear"). */
const char *kfb_wx_code_text(uint8_t code, bool is_day, bool turkish);

/* Icon family for a WMO code. */
typedef enum {
    KFB_WXI_CLEAR = 0,
    KFB_WXI_PARTLY,
    KFB_WXI_CLOUDY,
    KFB_WXI_FOG,
    KFB_WXI_DRIZZLE,
    KFB_WXI_RAIN,
    KFB_WXI_SNOW,
    KFB_WXI_THUNDER,
} kfb_wx_icon_t;

kfb_wx_icon_t kfb_wx_code_icon(uint8_t code);

/* 8-point compass name of a wind direction: "KB" / "NW". */
const char *kfb_wx_compass(uint16_t deg, bool turkish);

/* Built-in city list: Erzin (default) first, then the 81 provinces
 * (city centres) in Turkish alphabetical order. */
int kfb_city_count(void);
const char *kfb_city_name(int index);
void kfb_city_loc(int index, kfb_loc_t *out);

#ifdef __cplusplus
}
#endif
