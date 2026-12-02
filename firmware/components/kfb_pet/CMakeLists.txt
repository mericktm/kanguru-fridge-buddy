idf_component_register(
    SRCS "kfb_pet_math.c" "kfb_pet.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES kfb_storage esp_timer
)
