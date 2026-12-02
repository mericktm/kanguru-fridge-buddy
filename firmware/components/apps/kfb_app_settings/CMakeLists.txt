idf_component_register(
    SRCS "app_settings.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_navigation
    PRIV_REQUIRES kfb_ui kfb_display kfb_power kfb_network kfb_storage kfb_time kfb_sensors kfb_core kfb_app_home kfb_app_setup kfb_admin
                  esp_app_format esp_timer esp_hw_support
)
