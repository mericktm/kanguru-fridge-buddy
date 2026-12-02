idf_component_register(
    SRCS "kfb_imu.c" "kfb_battery.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES kfb_hardware kfb_storage esp_driver_gpio esp_driver_i2c esp_adc esp_timer
)
