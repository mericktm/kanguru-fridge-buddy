/*
 * Kanguru Fridge Buddy - board definition
 * Board: Waveshare ESP32-S3-Touch-LCD-1.28
 * Source: Waveshare "ESP32-S3-Touch-LCD-1.28 Rev3" schematic.
 *
 * Every GPIO used by the firmware is defined here and nowhere else.
 * If your board revision differs, change this file only.
 */
#pragma once

#include "driver/gpio.h"
#include "driver/spi_common.h"
#include "driver/i2c_types.h"

/* ---- LCD: GC9A01A, 4-wire SPI ---- */
#define KFB_PIN_LCD_DC       GPIO_NUM_8
#define KFB_PIN_LCD_CS       GPIO_NUM_9
#define KFB_PIN_LCD_SCLK     GPIO_NUM_10
#define KFB_PIN_LCD_MOSI     GPIO_NUM_11
#define KFB_PIN_LCD_MISO     GPIO_NUM_12   /* wired, not used */
#define KFB_PIN_LCD_RST      GPIO_NUM_14
#define KFB_PIN_LCD_BL       GPIO_NUM_2    /* N-MOSFET, high = on, PWM */

#define KFB_LCD_HOST         SPI2_HOST
#define KFB_LCD_H_RES        240
#define KFB_LCD_V_RES        240
#define KFB_LCD_DRAW_LINES   40            /* partial buffer height */

/* ---- Shared I2C bus: CST816S touch + QMI8658 IMU ---- */
#define KFB_PIN_I2C_SDA      GPIO_NUM_6
#define KFB_PIN_I2C_SCL      GPIO_NUM_7
#define KFB_I2C_PORT         I2C_NUM_0
#define KFB_I2C_FREQ_HZ      400000

/* ---- Touch: CST816S ---- */
#define KFB_PIN_TP_INT       GPIO_NUM_5
#define KFB_PIN_TP_RST       GPIO_NUM_13
#define KFB_ADDR_CST816S     0x15

/* ---- IMU: QMI8658A ----
 * Schematic: IMU_INT1 -> GPIO4, IMU_INT2 -> GPIO3.
 * The original product prompt listed them the other way round.
 * Confirm on hardware with the console command `imu probe`. */
/* IMU axes in screen terms, for the spirit level: screen X to the right,
 * Y up, Z out of the screen towards the viewer. Each value is
 * sign * axis (1 = IMU X, 2 = IMU Y, 3 = IMU Z). Check with `level raw`:
 * flat on a table -> z ~ +1 g; standing on its bottom edge -> y ~ +1 g;
 * standing on its left edge -> x ~ +1 g. */
#define KFB_IMU_SCREEN_X     (+1)
#define KFB_IMU_SCREEN_Y     (+2)
#define KFB_IMU_SCREEN_Z     (+3)
#define KFB_PIN_IMU_INT1     GPIO_NUM_4
#define KFB_PIN_IMU_INT2     GPIO_NUM_3
#define KFB_ADDR_QMI8658_A   0x6B          /* SA0 high */
#define KFB_ADDR_QMI8658_B   0x6A          /* SA0 low  */

/* ---- Battery: 200k / 100k divider into ADC1_CH0 ---- */
#define KFB_PIN_BAT_ADC      GPIO_NUM_1
#define KFB_BAT_DIVIDER      3.0f

/* ---- Wi-Fi radio ----
 * Max TX power in 0.25 dBm units (34 = 8.5 dBm).
 * Measured 19.11.2026 on this board: at the driver default (20 dBm) the router
 * never answered authentication (reason 2 AUTH_EXPIRE); at 8.5 dBm it connects
 * reliably, also next to the fridge door (RSSI -63..-70 dBm). Values between
 * 8.5 and 20 dBm are untested. Console override: wifi txpower <dBm>. */
#define KFB_WIFI_TX_QDBM     34

/* ---- USB power sense ----
 * No charge-status pin reaches the ESP32 (the ETA6096 CHRG output only
 * drives the red LED). The CH343P USB-UART bridge is powered from USB, so
 * its TXD (our UART0 RX) idles high only while a cable is plugged in.
 * Read as a plain input next to the UART; check with `power`. */
#define KFB_PIN_USB_SENSE    GPIO_NUM_44

/* ---- Misc ---- */
#define KFB_PIN_BOOT_BTN     GPIO_NUM_0    /* only physical button; readable after boot */
