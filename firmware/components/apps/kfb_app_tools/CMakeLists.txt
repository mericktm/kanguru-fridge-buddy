idf_component_register(
    SRCS "app_wifi.c" "app_level.c" "level_math.c" "app_decide.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_navigation
    PRIV_REQUIRES kfb_ui kfb_kanguru kfb_network kfb_core kfb_storage kfb_hardware kfb_touch esp_timer esp_hw_support
)
