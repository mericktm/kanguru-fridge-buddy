#pragma once

/* Registers all V1 apps in menu order: the real ones built so far
 * (phase 4: clock, world clock, calendar, timers; phase 5: weather; phases 6-7: gold, currency, news, Wi-Fi, level) and "coming soon"
 * placeholders for the rest. Each placeholder is replaced by its real
 * component when that phase lands. */
void kfb_app_stubs_register(void);
