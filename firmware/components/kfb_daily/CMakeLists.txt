idf_component_register(
    SRCS "kfb_daily_data.c" "kfb_daily.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_feed
    PRIV_REQUIRES esp_rom json kfb_news kfb_time kfb_ui kfb_network kfb_storage
)
