idf_component_register(
    SRCS "app_weather.c" "wx_icons.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_navigation
    PRIV_REQUIRES kfb_ui kfb_weather kfb_kanguru
)
