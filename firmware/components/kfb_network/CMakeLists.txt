idf_component_register(
    SRCS "kfb_net.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES kfb_core kfb_hardware kfb_storage esp_wifi esp_netif esp_event esp_http_client esp_timer mbedtls json
)
