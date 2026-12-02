idf_component_register(
    SRCS "kfb_prov.c" "kfb_prov_page.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_http_server json kfb_network kfb_ui lwip esp_timer esp_hw_support
)
