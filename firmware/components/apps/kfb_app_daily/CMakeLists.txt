idf_component_register(
    SRCS "app_daily.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_navigation
    PRIV_REQUIRES kfb_ui kfb_daily kfb_kanguru
)
