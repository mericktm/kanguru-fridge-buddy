idf_component_register(
    SRCS "kfb_backup.c" "kfb_admin.c" "kfb_admin_api.c" "kfb_admin_confirm.c" "kfb_admin_ota.c"
         "kfb_admin_log.c" "kfb_admin_page.c" "kfb_admin_app.c"
    INCLUDE_DIRS "include"
    EMBED_TXTFILES "panel/panel.html"
    REQUIRES kfb_navigation
    PRIV_REQUIRES esp_http_server json app_update esp_app_format esp_partition spi_flash esp_timer esp_hw_support lwip
                  kfb_core kfb_display kfb_ui kfb_network kfb_storage kfb_power kfb_pet kfb_time kfb_weather kfb_news
                  kfb_market kfb_stocks kfb_feed kfb_kanguru kfb_app_home kfb_soak
)
