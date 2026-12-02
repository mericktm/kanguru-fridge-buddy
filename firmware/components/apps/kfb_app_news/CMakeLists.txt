idf_component_register(
    SRCS "app_news.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_navigation
    PRIV_REQUIRES kfb_ui kfb_news kfb_kanguru
)
