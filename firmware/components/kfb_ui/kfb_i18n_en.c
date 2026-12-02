/* English (also the fallback for missing translations) */
#include "kfb_i18n_tables.h"

const kfb_i18n_table_t kfb_i18n_en_table = {
    .strings = {
        [KFB_STR_TIME_NOT_SET] = "Time not set",
        [KFB_STR_HELLO] = "Hello!",
        [KFB_STR_APPS] = "Apps",
        [KFB_STR_FAVORITE] = "Favorite",
        [KFB_STR_COMING_SOON] = "Coming soon",
        [KFB_STR_BRIGHTNESS] = "Brightness",
        [KFB_STR_SAVER] = "Saver",
        [KFB_STR_WIFI] = "Wi-Fi",
        [KFB_STR_TOUCH_TEST] = "Touch test",
        [KFB_STR_TAP_TARGET] = "Tap the target",
        [KFB_STR_DONE] = "Done",
    },
    .days = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"},
    .months = {"January", "February", "March", "April", "May", "June",
               "July", "August", "September", "October", "November", "December"},
};
