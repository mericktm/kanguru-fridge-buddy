idf_component_register(
    SRCS "kfb_tz.c" "kfb_days.c" "kfb_zone.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES kfb_storage
)
