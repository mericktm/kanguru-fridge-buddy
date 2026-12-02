/* Host stand-in for the weather service: serves the sample Open-Meteo
 * response from tests/host/data and lets the harness set the status. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "kfb_weather.h"

kfb_wx_t g_wx;
kfb_wx_status_t g_wx_st;
static kfb_loc_t s_loc;

void wx_stub_load(const char *path)
{
    FILE *f = fopen(path, "rb");
    static char buf[65536];
    size_t n = f ? fread(buf, 1, sizeof(buf) - 1, f) : 0;
    if (f) fclose(f);
    buf[n] = 0;
    memset(&g_wx, 0, sizeof(g_wx));
    kfb_wx_parse(buf, n, &g_wx);
    kfb_city_loc(0, &s_loc);
    g_wx.loc = s_loc;
    g_wx.fetched_at = time(NULL) - 12 * 60;
    g_wx_st.has_data = true;
    g_wx_st.generation++;
}

void kfb_weather_get(kfb_wx_t *d, kfb_wx_status_t *st)
{
    if (d) *d = g_wx;
    if (st) *st = g_wx_st;
}
uint32_t kfb_weather_generation(void) { return g_wx_st.generation; }
void kfb_weather_request(kfb_wx_req_t why) { (void)why; }
void kfb_weather_location(kfb_loc_t *out) { *out = s_loc; }
void kfb_weather_set_location(const kfb_loc_t *loc) { s_loc = *loc; g_wx_st.generation++; }
void kfb_weather_request_ip_location(void) {}
