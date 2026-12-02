idf_component_register(
    SRCS "kfb_storage.c" "kfb_identity.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES nvs_flash vfs esp_rom esp_hw_support
)
