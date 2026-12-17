#ifndef TOUCH_DRIVER_H
#define TOUCH_DRIVER_H

#include <lvgl.h>
#include "config.h"

#if !defined(HARDWARE_P4_7) && !defined(HARDWARE_P4_101)
// Forward declaration for S3
class LGFX;
#endif

// Touch driver class
class TouchDriver {
public:
    TouchDriver();
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
    bool init();  // P4: No LCD instance needed
#else
    bool init(LGFX *lcd);  // S3: Needs LCD instance
#endif
    lv_indev_t* getInputDevice() { return indev; }
    
private:
    lv_indev_t *indev;
    
    static void my_touchpad_read(lv_indev_t *indev, lv_indev_data_t *data);
};

// Diagnostic reads. Product id is empty until a successful id read.
// touchReadPoints returns false when the controller does not answer.
const char* touchProductId();
// Read the product id again. True when a non-empty id was stored.
bool touchRereadProductId();
// True once the controller has answered since init, even if the id is empty.
bool touchControllerAnswered();
bool touchReadPoints(uint8_t* count, uint16_t* xs, uint16_t* ys, uint8_t max_points);

#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
// Mirror a GT911 point when ft_system/display_rot is 2 (180 degrees).
// The MIPI flush mirrors pixels; this keeps the finger on the same widget.
void p4MapTouchForRotation(uint16_t& x, uint16_t& y);
#endif

#endif // TOUCH_DRIVER_H
