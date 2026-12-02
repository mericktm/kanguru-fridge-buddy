idf_component_register(
    SRCS "kfb_app.c" "kfb_icons.c" "kfb_menu.c" "kfb_quick.c" "kfb_nav.c" "kfb_notify.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_touch
    PRIV_REQUIRES kfb_ui kfb_display kfb_storage kfb_core kfb_sensors kfb_network kfb_animations
)
