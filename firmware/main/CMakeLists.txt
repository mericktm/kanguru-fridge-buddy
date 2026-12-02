idf_component_register(
    SRCS "main.c" "kfb_test_screen.c" "kfb_console_cmds.c"
    INCLUDE_DIRS "."
    REQUIRES kfb_core kfb_hardware kfb_display kfb_touch kfb_sensors kfb_storage
             kfb_network kfb_diagnostics kfb_ui kfb_animations kfb_kanguru kfb_app_home
             kfb_navigation kfb_app_stubs kfb_app_touchcal kfb_timers kfb_time kfb_weather kfb_feed kfb_market kfb_stocks kfb_news kfb_app_tools kfb_daily kfb_pet kfb_power kfb_app_setup kfb_prov kfb_admin kfb_soak kfb_prayer json
             console esp_timer esp_driver_gpio esp_driver_uart
)
