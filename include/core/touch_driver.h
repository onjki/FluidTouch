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

#endif // TOUCH_DRIVER_H
