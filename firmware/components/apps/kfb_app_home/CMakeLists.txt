idf_component_register(
    SRCS "kfb_home.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES kfb_core kfb_display kfb_sensors kfb_network kfb_ui kfb_kanguru kfb_animations kfb_navigation kfb_touch kfb_daily kfb_pet
)
