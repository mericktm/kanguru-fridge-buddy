idf_component_register(
    SRCS "kfb_feed.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_navigation
    PRIV_REQUIRES kfb_core kfb_ui kfb_network
)
