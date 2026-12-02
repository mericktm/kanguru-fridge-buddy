idf_component_register(
    SRCS "kfb_wx_data.c" "kfb_cities.c" "kfb_weather.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES json esp_rom kfb_core kfb_network kfb_storage kfb_ui kfb_navigation kfb_feed
)
