#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Serial console (UART0 via the CH343P bridge, 115200 baud).
 * Call kfb_diag_console_init(), register commands, then kfb_diag_console_start(). */
esp_err_t kfb_diag_console_init(void);
esp_err_t kfb_diag_console_start(void);

/* Measured CPU load over window_ms using FreeRTOS run-time counters:
 * per core (100 - idle task share) and the top tasks. Prints to stdout. */
esp_err_t kfb_diag_print_cpu(uint32_t window_ms);

/* Internal RAM, DMA-capable RAM and PSRAM: free, minimum ever free, largest block. */
void kfb_diag_print_heap(void);

/* Chip, flash, PSRAM, firmware and IDF versions. */
void kfb_diag_print_inventory(void);

#ifdef __cplusplus
}
#endif
