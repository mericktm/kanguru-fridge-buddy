/* Private between kfb_nav.c, kfb_menu.c and kfb_quick.c. LVGL task only. */
#pragma once

#include "kfb_app.h"
#include "lvgl.h"

lv_obj_t *kfb_menu_create(void);                 /* persistent screen */
void kfb_menu_rotate(int dir);                   /* -1 / +1, animated */
void kfb_menu_refresh(void);                     /* rebuild names / favorite mark */
void kfb_menu_reset_zoom(void);
const kfb_app_t *kfb_menu_current(void);
void kfb_menu_select(const kfb_app_t *app);      /* centre this app */
/* Grows the centre icon, then calls done(app). */
void kfb_menu_launch(void (*done)(const kfb_app_t *app));

void kfb_quick_open_internal(void);
void kfb_quick_close_internal(void);

void kfb_notify_init_internal(void);              /* nav init, lock held */
