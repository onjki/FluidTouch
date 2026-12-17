#include "core/touch_driver.h"
#include "core/display_driver.h"
#include "core/power_manager.h"
#include "diag/diag_console.h"
#include "debug_log.h"
#include <Wire.h>
#include <stdio.h>
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
#include <Preferences.h>
#endif

static bool s_touch_ok = false;
static char s_touch_product[8] = "";
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
static bool s_touch_answered = false;
#endif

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

#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
// True when a non-empty product id was stored. Sets s_touch_answered when
// the GT911 ACKs, even if the id bytes are empty.
static bool readGT911ProductId() {
    Wire.beginTransmission(GT911_ADDR);
    if (Wire.endTransmission() != 0) return false;
    s_touch_answered = true;
    Wire.beginTransmission(GT911_ADDR);
    Wire.write((uint8_t)(GT911_PRODUCT_ID >> 8));
    Wire.write((uint8_t)(GT911_PRODUCT_ID & 0xFF));
    if (Wire.endTransmission() != 0) return false;
    if (Wire.requestFrom((uint8_t)GT911_ADDR, (uint8_t)4) != 4) return false;
    char id[5];
    bool any = false;
    for (int i = 0; i < 4; i++) {
        char c = (char)Wire.read();
        bool printable = c >= 32 && c < 127;
        id[i] = printable ? c : '\0';
        any = any || printable;
    }
    id[4] = '\0';
    if (!any) return false;
    for (int i = 0; i < 5; i++) s_touch_product[i] = id[i];
    s_touch_ok = true;
    return true;
}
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
    
    // Verify GT911 is present. The id read is retried from setup; an empty
    // id here is not a failed init.
    if (readGT911ProductId()) {
        Serial.printf("  GT911 found at 0x%02X\n", GT911_ADDR);
        Serial.printf("  GT911 product id: %s\n", s_touch_product);
    } else if (s_touch_answered) {
        Serial.printf("  GT911 found at 0x%02X\n", GT911_ADDR);
        Serial.println("  WARNING: GT911 product id is empty");
    } else {
        Serial.println("  WARNING: GT911 not responding!");
        s_touch_ok = false;
    }
#else
    // S3: Store LCD instance for touch reading
    lcd_instance = lcd;
    Serial.printf("Touch I2C pins: SDA=%d, SCL=%d (managed by LovyanGFX)\n", TOUCH_SDA, TOUCH_SCL);
    Serial.println("Touch Controller: GT911 initialized by LovyanGFX");
    s_touch_ok = true;
    snprintf(s_touch_product, sizeof(s_touch_product), "GT911");
#endif
    
    // Register touch controller with LVGL
    indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, my_touchpad_read);
    
    Serial.println("Touch driver registered with LVGL");
    return true;
}

#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
static void gt911ClearStatus() {
    Wire.beginTransmission(GT911_ADDR);
    Wire.write((uint8_t)(GT911_POINT_INFO >> 8));
    Wire.write((uint8_t)(GT911_POINT_INFO & 0xFF));
    Wire.write((uint8_t)0x00);
    Wire.endTransmission();
}

// false = the controller did not answer. count 0 = answered, no finger down.
static bool readGT911Points(uint8_t* count, uint16_t* xs, uint16_t* ys, uint8_t max_points) {
    *count = 0;
    Wire.beginTransmission(GT911_ADDR);
    Wire.write((uint8_t)(GT911_POINT_INFO >> 8));
    Wire.write((uint8_t)(GT911_POINT_INFO & 0xFF));
    if (Wire.endTransmission() != 0) return false;
    if (Wire.requestFrom((uint8_t)GT911_ADDR, (uint8_t)1) != 1) return false;

    uint8_t status = Wire.read();
    uint8_t n = status & 0x0F;
    if (!(status & 0x80) || n == 0) {
        gt911ClearStatus();
        return true;
    }
    if (n > max_points) n = max_points;
    if (n > 5) n = 5;

    Wire.beginTransmission(GT911_ADDR);
    Wire.write((uint8_t)(GT911_POINT_1 >> 8));
    Wire.write((uint8_t)(GT911_POINT_1 & 0xFF));
    if (Wire.endTransmission() != 0) return false;
    uint8_t need = n * 8;
    if (Wire.requestFrom((uint8_t)GT911_ADDR, need) != need) {
        gt911ClearStatus();
        return false;
    }
    for (uint8_t i = 0; i < n; i++) {
        uint8_t data[8];
        for (int b = 0; b < 8; b++) data[b] = Wire.read();
        // GT911 point record: [0]=track id, [1..2]=X lo/hi, [3..4]=Y lo/hi, [5..6]=size
        xs[i] = (uint16_t)(data[2] << 8 | data[1]);
        ys[i] = (uint16_t)(data[4] << 8 | data[3]);
        p4MapTouchForRotation(xs[i], ys[i]);
    }
    *count = n;
    gt911ClearStatus();
    return true;
}

void p4MapTouchForRotation(uint16_t& x, uint16_t& y) {
    static bool loaded = false;
    static bool rot180 = false;
    if (!loaded) {
        Preferences prefs;
        prefs.begin(PREFS_SYSTEM_NAMESPACE, true);
        rot180 = prefs.getUChar("display_rot", 0) == 2;
        prefs.end();
        loaded = true;
    }
    if (rot180) {
        x = (uint16_t)(SCREEN_WIDTH - 1 - x);
        y = (uint16_t)(SCREEN_HEIGHT - 1 - y);
    }
}

static bool readGT911Touch(uint16_t *x, uint16_t *y) {
    uint8_t n = 0;
    uint16_t xs[1], ys[1];
    if (!readGT911Points(&n, xs, ys, 1) || n == 0) return false;
    *x = xs[0];
    *y = ys[0];
    return true;
}
#endif

const char* touchProductId() {
    return s_touch_product;
}

bool touchRereadProductId() {
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
    return readGT911ProductId();
#else
    return s_touch_product[0] != '\0';
#endif
}

bool touchControllerAnswered() {
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
    return s_touch_answered;
#else
    return s_touch_ok || s_touch_product[0] != '\0';
#endif
}

bool touchReadPoints(uint8_t* count, uint16_t* xs, uint16_t* ys, uint8_t max_points) {
    if (!count || !xs || !ys || max_points == 0) return false;
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
    return readGT911Points(count, xs, ys, max_points);
#else
    *count = 0;
    if (!s_touch_ok) return false;
    if (touchPoint.pressed && max_points > 0) {
        xs[0] = touchPoint.x;
        ys[0] = touchPoint.y;
        *count = 1;
    }
    return true;
#endif
}

// LVGL touchpad read callback
void TouchDriver::my_touchpad_read(lv_indev_t *indev, lv_indev_data_t *data) {
    uint16_t x = 0, y = 0;
    bool touch_detected = false;

    if (diagConsumePointer(&x, &y, &touch_detected)) {
        data->point.x = x;
        data->point.y = y;
        data->state = touch_detected ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        if (touch_detected) PowerManager::onUserActivity();
        return;
    }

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
            LOG_PRINTF("Touch: wake tap (power state %d), not passed to LVGL\n",
                       (int)PowerManager::getCurrentState());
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
