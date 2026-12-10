#include "core/touch_driver.h"
#include "core/display_driver.h"
#include "core/power_manager.h"
#include <Wire.h>

// Static touch point data
static struct {
    uint16_t x;
    uint16_t y;
    bool pressed;
    bool was_pressed;  // Track previous state for edge detection
    bool waking_from_dim;  // Suppress the wakeup touch from reaching LVGL
} touchPoint = {0, 0, false, false, false};

#if !defined(HARDWARE_P4_7) && !defined(HARDWARE_P4_101)
// S3: Static LCD instance pointer (set during init)
static LGFX *lcd_instance = nullptr;
#endif

// Constructor
TouchDriver::TouchDriver() : indev(nullptr) {
}

// Initialize touch controller
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
bool TouchDriver::init() {
#else
bool TouchDriver::init(LGFX *lcd) {
#endif
    Serial.println("Initializing touch controller...");
    
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
    // P4: Initialize I2C for GT911
    Wire.begin(TOUCH_SDA, TOUCH_SCL);
    Wire.setClock(400000);  // 400kHz
    Wire.setTimeOut(100);
    delay(50);
    
    // Reset GT911
    if (TOUCH_RST >= 0) {
        pinMode(TOUCH_RST, OUTPUT);
        pinMode(TOUCH_INT, OUTPUT);
        
        digitalWrite(TOUCH_RST, LOW);
        digitalWrite(TOUCH_INT, LOW);
        delay(10);
        
        digitalWrite(TOUCH_RST, HIGH);
        delay(10);
        
        // Set INT to input for normal operation
        pinMode(TOUCH_INT, INPUT);
    }
    
    Serial.printf("Touch I2C pins: SDA=%d, SCL=%d, RST=%d, INT=%d\n", TOUCH_SDA, TOUCH_SCL, TOUCH_RST, TOUCH_INT);
    
    // Verify GT911 is present
    Wire.beginTransmission(GT911_ADDR);
    if (Wire.endTransmission() == 0) {
        Serial.printf("  GT911 found at 0x%02X\n", GT911_ADDR);
    } else {
        Serial.println("  WARNING: GT911 not responding!");
    }
#else
    // S3: Store LCD instance for touch reading
    lcd_instance = lcd;
    Serial.printf("Touch I2C pins: SDA=%d, SCL=%d (managed by LovyanGFX)\n", TOUCH_SDA, TOUCH_SCL);
    Serial.println("Touch Controller: GT911 initialized by LovyanGFX");
#endif
    
    // Register touch controller with LVGL
    indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, my_touchpad_read);
    
    Serial.println("Touch driver registered with LVGL");
    return true;
}

#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
// P4: Read GT911 touch via I2C
static bool readGT911Touch(uint16_t *x, uint16_t *y) {
    uint8_t data[8];
    
    // Read touch status
    Wire.beginTransmission(GT911_ADDR);
    Wire.write(GT911_POINT_INFO >> 8);
    Wire.write(GT911_POINT_INFO & 0xFF);
    if (Wire.endTransmission() != 0) {
        return false;
    }
    
    if (Wire.requestFrom(GT911_ADDR, 1) != 1) {
        return false;
    }
    
    uint8_t touch_num = Wire.read();
    if (!(touch_num & 0x80) || (touch_num & 0x0F) == 0) {
        // No valid touch data or no touches
        // Clear status
        Wire.beginTransmission(GT911_ADDR);
        Wire.write(GT911_POINT_INFO >> 8);
        Wire.write(GT911_POINT_INFO & 0xFF);
        Wire.write(0x00);
        Wire.endTransmission();
        return false;
    }
    
    // Read first touch point coordinates
    Wire.beginTransmission(GT911_ADDR);
    Wire.write(GT911_POINT_1 >> 8);
    Wire.write(GT911_POINT_1 & 0xFF);
    if (Wire.endTransmission() != 0) {
        return false;
    }
    
    if (Wire.requestFrom(GT911_ADDR, 6) != 6) {
        return false;
    }
    
    for (int i = 0; i < 6; i++) {
        data[i] = Wire.read();
    }
    
    *x = data[1] << 8 | data[0];
    *y = data[3] << 8 | data[2];
    
    // Clear status
    Wire.beginTransmission(GT911_ADDR);
    Wire.write(GT911_POINT_INFO >> 8);
    Wire.write(GT911_POINT_INFO & 0xFF);
    Wire.write(0x00);
    Wire.endTransmission();
    
    return true;
}
#endif

// LVGL touchpad read callback
void TouchDriver::my_touchpad_read(lv_indev_t *indev, lv_indev_data_t *data) {
    uint16_t x, y;
    bool touch_detected = false;
    
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
    // P4: Read GT911 via I2C
    touch_detected = readGT911Touch(&x, &y);
#else
    // S3: Use LovyanGFX's getTouch() method
    if (!lcd_instance) {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    touch_detected = lcd_instance->getTouch(&x, &y);
#endif
    
    if (touch_detected) {
        touchPoint.x = x;
        touchPoint.y = y;
        touchPoint.pressed = true;
    } else {
        touchPoint.pressed = false;
    }
    
    // Detect touch press edge (transition from not pressed to pressed)
    if (touchPoint.pressed && !touchPoint.was_pressed) {
        // If display is not at full brightness, this touch is a wake-up tap —
        // restore brightness but suppress the touch from reaching LVGL
        if (PowerManager::getCurrentState() != PowerManager::FULL_BRIGHTNESS) {
            touchPoint.waking_from_dim = true;
        }
        // Notify power manager of user activity (restores brightness)
        PowerManager::onUserActivity();
    }
    
    // Clear the waking flag once the finger is lifted
    if (!touchPoint.pressed) {
        touchPoint.waking_from_dim = false;
    }
    
    touchPoint.was_pressed = touchPoint.pressed;
    
    if (touchPoint.pressed && !touchPoint.waking_from_dim) {
        data->state = LV_INDEV_STATE_PRESSED;
        data->point.x = touchPoint.x;
        data->point.y = touchPoint.y;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}
