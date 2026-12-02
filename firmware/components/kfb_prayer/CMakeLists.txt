idf_component_register(
    SRCS "kfb_pr_data.c" "kfb_prayer.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_feed
    PRIV_REQUIRES json esp_rom kfb_network kfb_storage kfb_weather
)
