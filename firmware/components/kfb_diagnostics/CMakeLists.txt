idf_component_register(
    SRCS "kfb_diag.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES console esp_timer esp_psram spi_flash esp_app_format
)
