#ifndef UI_SCALE_H
#define UI_SCALE_H

#include "config.h"

// Select only fonts already enabled in lv_conf.h. Keep the original S3 face.
template<class Font>
constexpr const Font* ui_font(const Font* normal, const Font* large) {
    return SCREEN_WIDTH > 800 ? large : normal;
}

// Tab layouts were drawn for the 800x480 CrowPanel. On that panel these are
// identity. On the 1024x600 P4 panels they scale into the taller content area
// (status bar and tab bar are outside tab coordinates).
constexpr int UI_REF_W = 800;
constexpr int UI_REF_CONTENT_H = 360;

constexpr int ui_x(int px) {
    return (int)((int32_t)px * SCREEN_WIDTH / UI_REF_W);
}

constexpr int ui_y(int px) {
    return (int)((int32_t)px * (SCREEN_HEIGHT - STATUS_BAR_HEIGHT - TAB_BUTTON_HEIGHT) / UI_REF_CONTENT_H);
}

#endif  // UI_SCALE_H
