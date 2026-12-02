idf_component_register(
    SRCS "kfb_app_stubs.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES kfb_navigation kfb_ui kfb_app_time kfb_app_weather kfb_app_market kfb_app_news kfb_app_tools kfb_app_run kfb_app_daily kfb_app_settings kfb_app_setup kfb_admin
)
