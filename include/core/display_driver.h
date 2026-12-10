#ifndef DISPLAY_DRIVER_H
#define DISPLAY_DRIVER_H

#include <lvgl.h>
#include "config.h"

#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
// ESP32-P4: No LovyanGFX, using esp_lcd
#else
// ESP32-S3: Using LovyanGFX
#include <LovyanGFX.hpp>
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>
#include <lgfx/v1/touch/Touch_GT911.hpp>

// LovyanGFX configuration for Elecrow CrowPanel 7" S3
class LGFX : public lgfx::LGFX_Device
{
public:
  lgfx::Bus_RGB     _bus_instance;
  lgfx::Panel_RGB   _panel_instance;
  lgfx::Touch_GT911 _touch_instance;

  LGFX(void);
};
#endif

// Display driver class
class DisplayDriver {
public:
    DisplayDriver();
    bool init();
    lv_display_t* getDisplay() { return disp; }
    bool isReady() const { return ready; }
    uint8_t getBacklight() const { return backlight_percent; }
    
#if !defined(HARDWARE_P4_7) && !defined(HARDWARE_P4_101)
    // Direct screen buffer access for screenshots (S3 only)
    LGFX* getLCD() { return &lcd; }
#endif
    
    // Backlight control (brightness 0-100 percentage, or use setBacklightOn/Off for simple on/off)
    void setBacklight(uint8_t brightness_percent);
    void setBacklightOn();
    void setBacklightOff();
    
    // Power management - deep sleep preparation
    void powerDown();
    
    // Display rotation (0 = normal, 2 = 180 degrees)
    void setRotation(uint8_t rotation);
    uint8_t getRotation() const;
    
private:
#if !defined(HARDWARE_P4_7) && !defined(HARDWARE_P4_101)
    LGFX lcd;  // S3 only
#endif
    lv_display_t *disp;
    lv_color_t *disp_draw_buf;
    lv_color_t *disp_draw_buf2;
    uint8_t current_rotation;
    bool ready;
    uint8_t backlight_percent;
    
    static void my_disp_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map);
};

#endif // DISPLAY_DRIVER_H
