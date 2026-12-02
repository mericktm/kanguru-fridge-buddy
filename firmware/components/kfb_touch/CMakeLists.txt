idf_component_register(
    SRCS "kfb_touch.c" "kfb_gesture.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_display
    PRIV_REQUIRES kfb_hardware esp_driver_gpio esp_lcd esp_timer
)
