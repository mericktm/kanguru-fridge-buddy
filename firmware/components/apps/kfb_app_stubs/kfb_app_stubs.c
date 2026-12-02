#include "kfb_app_stubs.h"

#include "kfb_app.h"
#include "kfb_app_time.h"
#include "kfb_app_weather.h"
#include "kfb_app_market.h"
#include "kfb_app_news.h"
#include "kfb_app_tools.h"
#include "kfb_app_run.h"
#include "kfb_app_daily.h"
#include "kfb_app_settings.h"
#include "kfb_app_setup.h"
#include "kfb_admin.h"

/* Every app of the plan is real now; this file only registers them in
 * menu order (the name stayed from the placeholder days). */
void kfb_app_stubs_register(void)
{
    const kfb_app_t *apps[] = {
        &kfb_app_clock, &kfb_app_world, &kfb_app_weather, &kfb_app_gold, &kfb_app_fx, &kfb_app_stocks, &kfb_app_calendar, &kfb_app_prayer,
        &kfb_app_news, &kfb_app_wifi, &kfb_app_level, &kfb_app_timers, &kfb_app_decision, &kfb_app_run, &kfb_app_settings,
        &kfb_app_daily,   /* hidden: opened from the home bubble */
        &kfb_app_setup,   /* hidden: first boot, Settings > Wi-Fi */
        &kfb_app_admin,   /* hidden: Settings > Admin panel */
    };
    for (size_t i = 0; i < sizeof(apps) / sizeof(apps[0]); i++) {
        kfb_app_register(apps[i]);
    }
}
