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
// CrowPanel Advance 7" / 10.1" ESP32-P4
// Both boards share the same pinout and display resolution (1024x600)
// Official specs: https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen
#define LCD_RST_PIN   41
#define LCD_BL_PIN    31  // PWM backlight control
#define LCD_BL_POWER  29  // Backlight power enable (HIGH = ON)

#define TOUCH_SDA  45
#define TOUCH_SCL  46
#define TOUCH_RST  40
#define TOUCH_INT  42

// UART pins for wired connection to FluidNC
// Using GPIO header pins (safe, not used by display/touch/wireless)
// User should connect: P4 TX (GPIO 2) -> FluidNC RX, P4 RX (GPIO 3) -> FluidNC TX
// Voltage level: 3.3V (compatible with FluidNC UART)
#define UART_TX_PIN 2
#define UART_RX_PIN 3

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

// UI Layout constants
#define STATUS_BAR_HEIGHT 60
#define TAB_BUTTON_HEIGHT 60

// Display buffer configuration
#define BUFFER_LINES 480  // Full screen buffer for smooth rendering (with 8MB PSRAM available)

// Timing constants
#define SPLASH_DURATION_MS 2500
#define LIMIT_SWITCH_HOLD_MS 500  // Duration to keep limit switch indicators visible after trigger clears

// Preferences namespaces
#define PREFS_NAMESPACE "fluidtouch"        // Machine configurations
#define PREFS_SYSTEM_NAMESPACE "ft_system"  // System flags (clean_shutdown, etc.)

// Screenshot server configuration
#define ENABLE_SCREENSHOT_SERVER true

// SD Card Configuration
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
// P4: 4-bit SDMMC mode
#define SD_MMC_CLK  43
#define SD_MMC_CMD  44
#define SD_MMC_D0   39
#define SD_MMC_D1   40
#define SD_MMC_D2   41
#define SD_MMC_D3   42
// No SD card present indicators - P4 boards don't expose these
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
