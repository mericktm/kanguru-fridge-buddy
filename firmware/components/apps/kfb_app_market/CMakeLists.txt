idf_component_register(
    SRCS "app_market.c" "app_stocks.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_navigation
    PRIV_REQUIRES kfb_ui kfb_market kfb_stocks kfb_kanguru
)
