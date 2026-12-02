idf_component_register(
    SRCS "kfb_power_math.c" "kfb_power.c" "kfb_charge_screen.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES kfb_hardware kfb_core kfb_display kfb_sensors kfb_touch kfb_navigation kfb_network kfb_feed
                  kfb_ui kfb_pet kfb_storage kfb_timers kfb_kanguru esp_driver_gpio esp_driver_uart esp_timer
                  esp_hw_support
)
