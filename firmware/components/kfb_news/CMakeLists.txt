idf_component_register(
    SRCS "kfb_rss.c" "kfb_news.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_feed
    PRIV_REQUIRES esp_rom kfb_time kfb_network kfb_storage
)
