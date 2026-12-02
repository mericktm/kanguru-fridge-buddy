#pragma once

#include <stdbool.h>

/* Console command registration and the shared sleep-current test. */
void kfb_console_register(void);
void kfb_sleep_test(int seconds, bool touch_wake);
void kfb_sleep_test_report_last(void);
int kfb_sleep_test_take_boot_request(void);
