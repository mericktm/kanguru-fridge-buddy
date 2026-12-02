idf_component_register(
    SRCS "kfb_display.c" "kfb_lv_mem.c"
    INCLUDE_DIRS "include"
    REQUIRES kfb_hardware
    PRIV_REQUIRES esp_driver_ledc esp_driver_gpio esp_lcd heap
)

# kfb_lv_mem.c provides LVGL's allocator (lv_malloc_core, ...). LVGL calls it,
# so tell the linker that LVGL needs this library (it is placed after LVGL).
idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
target_link_libraries(${lvgl_lib} INTERFACE ${COMPONENT_LIB})
