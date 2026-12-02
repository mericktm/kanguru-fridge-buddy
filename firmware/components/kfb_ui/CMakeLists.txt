idf_component_register(
    SRCS "kfb_i18n.c" "kfb_i18n_tr.c" "kfb_i18n_en.c" "tui.c" "tui_qr.c" "qrcodegen/qrcodegen.c"
         "fonts/kfb_font_ui_14.c" "fonts/kfb_font_ui_18.c" "fonts/kfb_font_clock_52.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES kfb_storage
)
