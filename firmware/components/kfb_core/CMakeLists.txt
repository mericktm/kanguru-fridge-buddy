idf_component_register(
    SRCS "kfb_core.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_event
    PRIV_REQUIRES app_update
)
