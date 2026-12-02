idf_component_register(
    SRCS "app_clock.c" "app_world.c" "app_calendar.c" "app_timers.c" "app_prayer.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_navigation
    PRIV_REQUIRES kfb_ui kfb_time kfb_timers kfb_prayer kfb_kanguru
)
