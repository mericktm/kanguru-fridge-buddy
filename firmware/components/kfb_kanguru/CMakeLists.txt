idf_component_register(
    SRCS "kfb_kanguru.c" "kfb_kanguru_loader.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES kfb_ui kfb_animations kfb_touch
)
