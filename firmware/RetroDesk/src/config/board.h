// RetroDesk – board configuration.
// Pick the board here (or with -D in platformio.ini). Every pin used by the drivers is in this file.
#pragma once
#if __has_include(<sdkconfig.h>)
#include <sdkconfig.h>   // CONFIG_IDF_TARGET_* – must be known before the board is chosen
#endif

#if !defined(RD_BOARD_C6_AMOLED_216) && !defined(RD_BOARD_AMOLED_241_V1) && !defined(RD_BOARD_AMOLED_241_V2) && !defined(RD_BOARD_CUSTOM)
#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define RD_BOARD_AMOLED_241_V1   // ESP32-S3 build: Waveshare ESP32-S3-Touch-AMOLED-2.41 V1
#else
#define RD_BOARD_C6_AMOLED_216   // default: Waveshare ESP32-C6-Touch-AMOLED-2.16
#endif
#endif

// ------------------------------------------------------------------------------------------
// Waveshare ESP32-C6-Touch-AMOLED-2.16 (CO5300 480x480 AMOLED, CST9220 touch, AXP2101 PMIC)
// ESP32-C6: one RISC-V core at 160 MHz, 512 KB SRAM and NO PSRAM -> no full frame buffer:
// the screen is rendered in strips (see core/gfx/screen.cpp). Pins as used by DeskPilot/SpotiPilot.
#if defined(RD_BOARD_C6_AMOLED_216)
#define RD_BOARD_NAME "Waveshare ESP32-C6-Touch-AMOLED-2.16"
#define RD_BOARD_REV ""
#define RD_PANEL_CO5300 1
#define RD_PANEL_W 480
#define RD_PANEL_H 480
#define RD_ROTATION 0
#define RD_QSPI_CS 15
#define RD_QSPI_SCK 0
#define RD_QSPI_D0 1
#define RD_QSPI_D1 2
#define RD_QSPI_D2 3
#define RD_QSPI_D3 4
#define RD_I2C_SDA 8              // PMIC, touch, RTC, IMU, audio codec
#define RD_I2C_SCL 7
#define RD_TOUCH_CST9220 1
#define RD_TOUCH_ADDR 0x5A
#define RD_TOUCH_RST 11
#define RD_TOUCH_INT 5
#define RD_PMIC_AXP2101 1         // battery, display reset (ALDO3), amplifier enable (ALDO2)
#define RD_HAS_RTC_PCF85063 1
#define RD_SD_SHARED_BUS 1        // the TF slot shares SCK/MOSI/MISO (GPIO0/1/2) with the display
#define RD_SD_CS 6
#define RD_SD_SCK 0
#define RD_SD_MOSI 1
#define RD_SD_MISO 2
#define RD_I2S_MCLK 19            // ES8311 codec (used from the music step on)
#define RD_I2S_BCLK 20
#define RD_I2S_DIN 21
#define RD_I2S_LRC 22
#define RD_I2S_DOUT 23
#define RD_FRAMEBUFFER 0          // no PSRAM
#define RD_DRAG_OUTLINE 1         // move windows as an outline (cheap on a single core)
#define RD_CORNER_INSET 12        // the panel has rounded corners: keep the taskbar ends away from them
#define RD_BAT_ADC -1
#define RD_BAT_PWR -1
#endif

// ------------------------------------------------------------------------------------------
// Waveshare ESP32-S3-Touch-AMOLED-2.41 (RM690B0 450x600 AMOLED, FT6336 touch, TF slot)
// Pins from the Waveshare wiki. V1 and V2 differ in display reset / TE and touch reset / INT.
#if defined(RD_BOARD_AMOLED_241_V1) || defined(RD_BOARD_AMOLED_241_V2)
#define RD_BOARD_NAME "Waveshare ESP32-S3-Touch-AMOLED-2.41"
#define RD_PANEL_RM690B0 1
#define RD_PANEL_W 450            // native (portrait) panel size
#define RD_PANEL_H 600
#define RD_PANEL_COL_OFFSET 16
#define RD_ROTATION 1             // 1 = landscape 600x450 (desktop), 0 = portrait 450x600
#define RD_QSPI_CS 9
#define RD_QSPI_SCK 10
#define RD_QSPI_D0 11
#define RD_QSPI_D1 12
#define RD_QSPI_D2 13
#define RD_QSPI_D3 14

#define RD_I2C_SDA 47             // touch, RTC, IMU, IO expander
#define RD_I2C_SCL 48
#define RD_EXPANDER_ADDR 0x20     // TCA9554-type IO expander ("EXIO0..7" in the wiki)

#if defined(RD_BOARD_AMOLED_241_V1)
#define RD_BOARD_REV "V1"
#define RD_LCD_RST 21             // GPIO
#define RD_LCD_RST_EXIO -1
#define RD_PWR_EN_EXIO 1          // EXIO1 = display power enable on V1
#define RD_TOUCH_RST 3
#define RD_TOUCH_INT -1           // EXIO2 on V1 (not used: touch is polled)
#else
#define RD_BOARD_REV "V2"
#define RD_LCD_RST -1
#define RD_LCD_RST_EXIO 0         // EXIO0 = display reset on V2
#define RD_PWR_EN_EXIO -1
#define RD_TOUCH_RST -1           // EXIO1 on V2
#define RD_TOUCH_RST_EXIO 1
#define RD_TOUCH_INT 3
#endif

#define RD_TOUCH_FT6336 1
#define RD_TOUCH_ADDR 0x38
// Touch coordinates are in native portrait orientation; these map them to the screen.
// If taps land in the wrong place, change these three lines.
#define RD_TOUCH_SWAP_XY 1
#define RD_TOUCH_INVERT_X 0
#define RD_TOUCH_INVERT_Y 1

#define RD_SD_CS 2                // TF card (SPI mode)
#define RD_SD_SCK 4
#define RD_SD_MOSI 5
#define RD_SD_MISO 6

#define RD_BAT_ADC 17             // battery voltage (through a divider)
#define RD_BAT_DIVIDER 3.0f       // V_bat = V_adc * divider – check with a multimeter
#define RD_BAT_PWR 16             // keep HIGH so the board stays on when running from the battery

#define RD_HAS_RTC_PCF85063 1     // RTC on the shared I2C bus (address 0x51)

// Optional I2S amplifier (MAX98357A) on free header pins – set to -1 if not connected
#define RD_I2S_BCLK -1
#define RD_I2S_LRC -1
#define RD_I2S_DOUT -1
#define RD_FRAMEBUFFER 1          // 540 KB frame buffer in PSRAM
#define RD_DRAG_OUTLINE 0
#define RD_CORNER_INSET 0
#endif

// ------------------------------------------------------------------------------------------
// Template for other boards: copy, fill in and select with -D RD_BOARD_CUSTOM
#if defined(RD_BOARD_CUSTOM)
#error "Fill in the pins for your board in src/config/board.h (RD_BOARD_CUSTOM section)"
#endif

// Screen size after rotation
#if RD_ROTATION == 1 || RD_ROTATION == 3
#define RD_SCREEN_W RD_PANEL_H
#define RD_SCREEN_H RD_PANEL_W
#else
#define RD_SCREEN_W RD_PANEL_W
#define RD_SCREEN_H RD_PANEL_H
#endif
