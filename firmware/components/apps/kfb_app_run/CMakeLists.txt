idf_component_register(
    SRCS "app_run.c" "run_math.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_navigation
    PRIV_REQUIRES kfb_ui kfb_power kfb_storage esp_hw_support
)
