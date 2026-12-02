idf_component_register(
    SRCS "kfb_timers_core.c" "kfb_timers.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES kfb_navigation kfb_ui kfb_storage esp_timer
)
