#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// Version
#define FLUIDTOUCH_VERSION "1.1.0"

// Display settings
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
// ESP32-P4 boards: 7" and 10.1" both use 1024x600
#define SCREEN_WIDTH  1024
#define SCREEN_HEIGHT 600
#else
// ESP32-S3 boards: 800x480
#define SCREEN_WIDTH  800
#define SCREEN_HEIGHT 480
#endif

// Hardware-specific pin configurations
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
// CrowPanel Advance 7" and 10.1" ESP32-P4.
// Both sizes are 1024x600 EK79007 MIPI-DSI + GT911. Elecrow's Lesson07
// board_config.h is identical for the two boards (same file hash in the
// 7" and 10.1" example repos, hardware V1.2):
//   https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen
//   example/V1.2/Arduino_Code/Lesson07-Turn_on_the_screen/board_config.h
#define LCD_RST_PIN    41
#define LCD_BL_PIN     31   // PWM backlight, active high
#define LCD_BL_PWM_HZ  30000

// Elecrow DPI timing (Lesson07 board_config.h), not the Waveshare 7B timings
#define LCD_DPI_MHZ  51
#define LCD_HPW      70
#define LCD_HBP      160
#define LCD_HFP      160
#define LCD_VPW      10
#define LCD_VBP      23
#define LCD_VFP      21

#define TOUCH_SDA  45
#define TOUCH_SCL  46
#define TOUCH_RST  40
#define TOUCH_INT  42

// Wired FluidNC link: Elecrow UART1 on the HY2.0-4P Crowtail UART connector.
// example/V1.2/Arduino_Code/Lesson04-Serial_port_usage/board_config.h
//   UART1_EXTRA_GPIO_TXD 47
//   UART1_EXTRA_GPIO_RXD 48
// 3.3 V logic. Cross over: panel TX -> controller RX, panel RX -> controller TX.
#define UART_TX_PIN 47
#define UART_RX_PIN 48
#define UART_PORT   1

#elif defined(HARDWARE_ADVANCE)
// CrowPanel 7" Advance - per Elecrow example code
// https://www.elecrow.com/pub/wiki/ESP32_Display-7.0_inch%28Advance_Series%29wiki.html
#define TOUCH_SDA  15
#define TOUCH_SCL  16
#define TOUCH_RST  -1  // Reset handled by STC8H1K28 microcontroller via I2C
#define TOUCH_INT  -1  // Not used
#else
// CrowPanel 7" Basic
#define TOUCH_SDA  19
#define TOUCH_SCL  20
#define TOUCH_RST  38
#define TOUCH_INT  -1
#endif

// Touch controller I2C address
#define GT911_ADDR 0x5D

// GT911 register addresses
#define GT911_POINT_INFO  0x814E
#define GT911_POINT_1     0x814F
#define GT911_CONFIG_REG  0x8047
#define GT911_PRODUCT_ID  0x8140

// UI Layout constants. The 1024x600 panels get a slightly taller bar so the
// Pause / Stop controls stay easy to hit.
#if SCREEN_HEIGHT > 480
#define STATUS_BAR_HEIGHT 72
#define TAB_BUTTON_HEIGHT 72
#else
#define STATUS_BAR_HEIGHT 60
#define TAB_BUTTON_HEIGHT 60
#endif

// Display buffer configuration
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
#define BUFFER_LINES 120  // Partial stripe; the DPI panel keeps its own full framebuffer in PSRAM
#else
#define BUFFER_LINES 480  // Full screen buffer for smooth rendering (with 8MB PSRAM available)
#endif

// Timing constants
#define SPLASH_DURATION_MS 2500
#define LIMIT_SWITCH_HOLD_MS 500  // Duration to keep limit switch indicators visible after trigger clears

// Preferences namespaces
#define PREFS_NAMESPACE "fluidtouch"        // Machine configurations
#define PREFS_SYSTEM_NAMESPACE "ft_system"  // System flags (clean_shutdown, etc.)

// Screenshot server. The P4 path has no LovyanGFX readRect, and the DPI
// framebuffer is written by LVGL's flush, so screenshots are disabled there.
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
#define ENABLE_SCREENSHOT_SERVER false
#else
#define ENABLE_SCREENSHOT_SERVER true
#endif

// SD Card Configuration
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
// The TF slot is on the board, but Elecrow's published V1.2 lessons do not
// include an SD pin map. Leave the SPI pins unused so we don't drive a guess.
#define SD_MOSI  -1
#define SD_MISO  -1
#define SD_CLK   -1
#define SD_CS    -1
#elif defined(HARDWARE_ADVANCE)
// Advance: SPI mode SD card
#define SD_MOSI  6
#define SD_MISO  4
#define SD_CLK   5
#define SD_CS    0  // Not actually connected - CS tied to GND in hardware (per Elecrow example)
#else
// Basic: SPI mode SD card
#define SD_MOSI  11
#define SD_MISO  13
#define SD_CLK   12
#define SD_CS    10
#endif

// Upload Configuration
#define FLUIDNC_UPLOAD_PATH "/fluidtouch/uploads/"  // Automatically created if missing

#endif // CONFIG_H
