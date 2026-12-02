idf_component_register(
    SRCS "app_setup.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_navigation
    PRIV_REQUIRES kfb_ui kfb_prov kfb_network kfb_storage kfb_time kfb_kanguru kfb_app_home
)
