idf_component_register(
    SRCS "kfb_soak.c" "kfb_stress.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES espcoredump esp_app_format esp_timer kfb_core kfb_feed kfb_storage kfb_navigation kfb_display
                  kfb_network kfb_power
)
