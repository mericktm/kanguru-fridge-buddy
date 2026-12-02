idf_component_register(
    SRCS "kfb_st_data.c" "kfb_stocks.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_feed
    PRIV_REQUIRES json esp_rom kfb_time kfb_network kfb_storage
)
