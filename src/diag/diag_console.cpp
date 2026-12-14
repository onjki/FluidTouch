#include "diag/diag_console.h"

#include "config.h"
#include "core/reliability.h"
#include "network/web_log.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_attr.h>
#include <esp_system.h>

namespace {

const char* resetReasonText(esp_reset_reason_t reason) {
    switch (reason) {
        case ESP_RST_POWERON: return "POWERON";
        case ESP_RST_EXT: return "EXT";
        case ESP_RST_SW: return "SW";
        case ESP_RST_PANIC: return "PANIC";
        case ESP_RST_INT_WDT: return "INT_WDT";
        case ESP_RST_TASK_WDT: return "TASK_WDT";
        case ESP_RST_WDT: return "WDT";
        case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
        case ESP_RST_BROWNOUT: return "BROWNOUT";
        case ESP_RST_SDIO: return "SDIO";
        case ESP_RST_USB: return "USB";
        case ESP_RST_JTAG: return "JTAG";
        case ESP_RST_EFUSE: return "EFUSE";
        case ESP_RST_PWR_GLITCH: return "PWR_GLITCH";
        case ESP_RST_CPU_LOCKUP: return "CPU_LOCKUP";
        case ESP_RST_UNKNOWN: return "UNKNOWN";
        default: return "UNKNOWN";
    }
}

bool resetReasonIsCrash(esp_reset_reason_t reason) {
    switch (reason) {
        case ESP_RST_PANIC:
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT:
        case ESP_RST_BROWNOUT:
        case ESP_RST_PWR_GLITCH:
        case ESP_RST_CPU_LOCKUP:
            return true;
        default:
            return false;
    }
}

// Survives software reset, panic, and watchdog. Power-on clears it; NVS
// keeps the same value across that. 0xFFFFFFFF means "no crash stored".
struct RstKeep {
    uint32_t magic;
    uint32_t last_panic;
    uint32_t last_boot;
};

constexpr uint32_t kRstMagic = 0x46545231; // 'FTR1'
constexpr uint32_t kNoPanic = 0xFFFFFFFFu;

RTC_NOINIT_ATTR RstKeep s_rst_keep;

const char* s_this_reset = "UNKNOWN";
const char* s_last_panic = "none";

}  // namespace

const char* diagThisResetReason() {
    return s_this_reset;
}

const char* diagLastPanicReason() {
    return s_last_panic;
}

void diagRecordReset() {
    esp_reset_reason_t reason = esp_reset_reason();
    s_this_reset = resetReasonText(reason);

    uint32_t panic = kNoPanic;
    auto panicOk = [](uint32_t code) {
        return code == kNoPanic ||
               (code <= static_cast<uint32_t>(ESP_RST_CPU_LOCKUP) &&
                resetReasonIsCrash(static_cast<esp_reset_reason_t>(code)));
    };
    // RTC memory is uninitialized on first power-up. Ignore a matching
    // magic whose crash code is not one this firmware stores.
    if (s_rst_keep.magic == kRstMagic && panicOk(s_rst_keep.last_panic)) {
        panic = s_rst_keep.last_panic;
    } else {
        Preferences prefs;
        if (prefs.begin(PREFS_SYSTEM_NAMESPACE, true)) {
            if (prefs.isKey("last_panic")) panic = prefs.getUChar("last_panic", 0);
            prefs.end();
        }
    }
    bool crash = resetReasonIsCrash(reason);
    if (crash) panic = static_cast<uint32_t>(reason);

    s_rst_keep.magic = kRstMagic;
    s_rst_keep.last_boot = static_cast<uint32_t>(reason);
    s_rst_keep.last_panic = panic;
    s_last_panic = (panic == kNoPanic) ? "none" : resetReasonText(static_cast<esp_reset_reason_t>(panic));

    if (crash) {
        Reliability::record(s_this_reset);
        Preferences prefs;
        if (prefs.begin(PREFS_SYSTEM_NAMESPACE, false)) {
            prefs.putUChar("last_panic", static_cast<uint8_t>(panic));
            prefs.end();
        }
    }

    webLogMirrorf("reset reason=%s last_panic=%s\n", s_this_reset, s_last_panic);
}

#if ENABLE_DIAG_CONSOLE

#include "build_info.h"
#include "config.h"
#include "debug_log.h"
#include "core/display_driver.h"
#include "core/touch_driver.h"
#include "core/power_manager.h"
#include "network/fluidnc_client.h"
#include "ui/machine_config.h"
#include "ui/ui_common.h"
#include "network/web_service.h"
#include "ui/upload_manager.h"

#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <cctype>
#include <cstdarg>
#include <esp_chip_info.h>
#include <esp_log.h>
#include <lvgl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <Wire.h>
#include "sdkconfig.h"

#if defined(CONFIG_ESP_HOSTED_ENABLED) || defined(CONFIG_ESP_HOSTED_ENABLE_BT_NIMBLE)
#include "esp32-hal-hosted.h"
#endif

#ifndef BOARD_VARIANT
#define BOARD_VARIANT "unknown"
#endif

namespace diag_detail {

enum VirtMode { V_IDLE = 0, V_HOLD, V_SWIPE };

struct Virt {
    VirtMode mode;
    int x1, y1, x2, y2;
    int cur_x, cur_y;
    uint32_t t0;
    uint32_t dur_ms;
    bool release_next;
};

Virt virt = {};

struct Mark {
    bool set;
    bool pass;
    char detail[64];
};

Mark mark_display = {};
Mark mark_backlight = {};
Mark mark_touch = {};
Mark mark_lvgl = {};

uint32_t flush_total = 0;
uint32_t flush_window = 0;
uint32_t window_start_ms = 0;
uint32_t last_fps = 0;
uint32_t last_pixels = 0;
uint32_t last_flush_us = 0;

char line_buf[160];
size_t line_len = 0;
bool console_on = true;
bool web_origin = false;
volatile bool web_has = false;
volatile bool web_done = false;
char web_line[160];

bool webDenied(const char* verb) {
    return strcmp(verb, "click") == 0 || strcmp(verb, "tap") == 0 || strcmp(verb, "press") == 0
        || strcmp(verb, "release") == 0 || strcmp(verb, "swipe") == 0
        || strcmp(verb, "factoryreset") == 0 || strcmp(verb, "wifiset") == 0
        || strcmp(verb, "wifitest") == 0;
}

void reply(const char* text) {
    if (!console_on) return;
    Serial.print("DIAG: ");
    Serial.println(text);
}

void replyf(const char* fmt, ...) {
    if (!console_on) return;
    char buf[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    Serial.print("DIAG: ");
    Serial.println(buf);
}

void setMark(Mark& mark, bool pass, const char* detail) {
    mark.set = true;
    mark.pass = pass;
    snprintf(mark.detail, sizeof(mark.detail), "%s", detail ? detail : "");
    replyf("%s %s", pass ? "PASS" : "FAIL", mark.detail);
}

const char* labelOf(lv_obj_t* obj) {
    if (!obj) return "";
    if (lv_obj_check_type(obj, &lv_label_class)) {
        const char* t = lv_label_get_text(obj);
        return t ? t : "";
    }
    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t* child = lv_obj_get_child(obj, i);
        if (child && lv_obj_check_type(child, &lv_label_class)) {
            const char* t = lv_label_get_text(child);
            return t ? t : "";
        }
    }
    return "";
}

bool containsNoCase(const char* hay, const char* needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char* p = hay; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

lv_obj_t* findTabview(lv_obj_t* obj) {
    if (!obj) return nullptr;
    if (lv_obj_check_type(obj, &lv_tabview_class)) return obj;
    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t* found = findTabview(lv_obj_get_child(obj, i));
        if (found) return found;
    }
    return nullptr;
}

const char* screenName() {
    lv_obj_t* tv = findTabview(lv_screen_active());
    if (!tv) return "no-tab";
    uint32_t idx = lv_tabview_get_tab_active(tv);
    lv_obj_t* bar = lv_tabview_get_tab_bar(tv);
    lv_obj_t* btn = bar ? lv_obj_get_child_by_type(bar, (int32_t)idx, &lv_button_class) : nullptr;
    const char* name = labelOf(btn);
    return (name && name[0]) ? name : "tab";
}

void clampPoint(int& x, int& y) {
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= SCREEN_WIDTH) x = SCREEN_WIDTH - 1;
    if (y >= SCREEN_HEIGHT) y = SCREEN_HEIGHT - 1;
}

void startHold(int x, int y, uint32_t dur_ms) {
    clampPoint(x, y);
    virt.mode = V_HOLD;
    virt.x1 = x;
    virt.y1 = y;
    virt.x2 = x;
    virt.y2 = y;
    virt.cur_x = x;
    virt.cur_y = y;
    virt.t0 = millis();
    virt.dur_ms = dur_ms;
    virt.release_next = false;
}

void startSwipe(int x1, int y1, int x2, int y2, uint32_t dur_ms) {
    clampPoint(x1, y1);
    clampPoint(x2, y2);
    virt.mode = V_SWIPE;
    virt.x1 = x1;
    virt.y1 = y1;
    virt.x2 = x2;
    virt.y2 = y2;
    virt.cur_x = x1;
    virt.cur_y = y1;
    virt.t0 = millis();
    virt.dur_ms = dur_ms < 1 ? 1 : dur_ms;
    virt.release_next = false;
}

struct WalkState {
    const char* query;
    lv_obj_t* match;
    int listed;
    bool listing;
};

void walk(lv_obj_t* obj, WalkState& st) {
    if (!obj || st.listed >= 40) return;
    if (!lv_obj_is_visible(obj)) return;
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_CLICKABLE)) {
        const char* label = labelOf(obj);
        char id[24];
        snprintf(id, sizeof(id), "%p", (void*)obj);
        bool id_match = st.query && (strcmp(st.query, id) == 0 ||
                                     (strncmp(id, "0x", 2) == 0 && strcmp(st.query, id + 2) == 0) ||
                                     (strncmp(st.query, "0x", 2) == 0 && strcmp(st.query + 2, id + 2) == 0));
        bool label_match = st.query && containsNoCase(label, st.query);
        if (st.listing) {
            lv_area_t a;
            lv_obj_get_coords(obj, &a);
            replyf("widget id=%s \"%s\" %d,%d %dx%d", id, label,
                   (int)a.x1, (int)a.y1, (int)(a.x2 - a.x1 + 1), (int)(a.y2 - a.y1 + 1));
            st.listed++;
        } else if (!st.match && (id_match || label_match)) {
            st.match = obj;
        }
    }
    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n && st.listed < 40 && (st.listing || !st.match); i++) {
        walk(lv_obj_get_child(obj, i), st);
    }
}

void walkAll(WalkState& st) {
    walk(lv_screen_active(), st);
    walk(lv_layer_top(), st);
}

void printHosted(char* buf, size_t n) {
#if defined(CONFIG_ESP_HOSTED_ENABLED) || defined(CONFIG_ESP_HOSTED_ENABLE_BT_NIMBLE)
    if (!hostedIsInitialized()) {
        snprintf(buf, n, "hosted=down");
        return;
    }
    uint32_t maj = 0, min = 0, pat = 0;
    hostedGetSlaveVersion(&maj, &min, &pat);
    const char* slave = hostedGetSlaveTargetName();
    snprintf(buf, n, "hosted=%u.%u.%u slave=%s", (unsigned)maj, (unsigned)min, (unsigned)pat,
             slave ? slave : "?");
#else
    snprintf(buf, n, "hosted=off");
    (void)n;
#endif
}

void cmdHelp() {
    reply("help commands:");
    reply("help");
    reply("info");
    reply("history");
    reply("status");
    reply("i2cscan");
    reply("touch");
    reply("tap x y");
    reply("press x y");
    reply("release");
    reply("swipe x1 y1 x2 y2 ms");
    reply("screen");
    reply("click <label-or-id>");
    reply("bl <0-100>");
    reply("perf");
    reply("wifi");
    reply("machines");
    reply("wifiset <slot> <ssid> <password>");
    reply("wifiscan");
    reply("wifitest <slot>");
    reply("uart");
    reply("log on|off");
    reply("rot");
    reply("rot 0|180");
    reply("pm");
    reply("pm test <dim_s> <off_s> (RAM only, reboot restores)");
    reply("panelwifi");
    reply("panelwifi <ssid> <password>");
    reply("panelwifi clear");
    reply("webpass");
    reply("webpass <password>");
    reply("webpass clear");
    reply("reboot");
    reply("factoryreset");
    reply("clicks inject LVGL pointer events only");
}

void cmdInfo() {
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    unsigned maj = chip.revision / 100;
    unsigned min = chip.revision % 100;
    lv_display_t* disp = lv_display_get_default();
    int w = disp ? lv_display_get_horizontal_resolution(disp) : SCREEN_WIDTH;
    int h = disp ? lv_display_get_vertical_resolution(disp) : SCREEN_HEIGHT;
    replyf("info board=%s model=%s revision=%u (v%u.%u) cpu=%uMHz flash=%u psram=%u free_psram=%u heap=%u last_reset=%s last_panic=%s uptime_ms=%lu version=%s git=%s res=%dx%d",
           BOARD_VARIANT, ESP.getChipModel(), (unsigned)chip.revision, maj, min,
           (unsigned)getCpuFrequencyMhz(),
           (unsigned)ESP.getFlashChipSize(),
           (unsigned)ESP.getPsramSize(),
           (unsigned)ESP.getFreePsram(),
           (unsigned)ESP.getFreeHeap(),
           diagThisResetReason(), diagLastPanicReason(),
           (unsigned long)millis(),
           FLUIDTOUCH_VERSION, FLUIDTOUCH_GIT, w, h);
}

void printMark(const char* name, const Mark& mark) {
    if (!mark.set) {
        replyf("status %s=SKIP not run", name);
        return;
    }
    replyf("status %s=%s %s", name, mark.pass ? "PASS" : "FAIL", mark.detail);
}

void cmdStatus() {
    printMark("display", mark_display);
    printMark("backlight", mark_backlight);
    printMark("touch", mark_touch);
    printMark("lvgl", mark_lvgl);
    char hosted[80];
    printHosted(hosted, sizeof(hosted));
    if (WiFi.status() == WL_CONNECTED) {
        replyf("status wifi=PASS ip=%s rssi=%d %s", WiFi.localIP().toString().c_str(),
               WiFi.RSSI(), hosted);
    } else {
        replyf("status wifi=SKIP status=%d %s", (int)WiFi.status(), hosted);
    }
    if (FluidNCClient::isSerialMode()) {
        const char* last = FluidNCClient::getLastStatusReport();
        replyf("status uart=PASS rx=%lu tx=%lu last=%s",
               (unsigned long)FluidNCClient::getUartBytesReceived(),
               (unsigned long)FluidNCClient::getUartBytesSent(),
               (last && last[0]) ? last : "(none)");
    } else {
        reply("status uart=SKIP not open");
    }
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
    reply("status sd=SKIP pinout not in Elecrow V1.2 lessons");
#else
    replyf("status sd=%s", UploadManager::isMounted() ? "PASS mounted" : "SKIP not mounted");
#endif
}

void cmdPm(char* args) {
    unsigned d = 0, o = 0;
    if (args && strncmp(args, "test", 4) == 0) {
        if (sscanf(args + 4, "%u %u", &d, &o) != 2 || d == 0 || o <= d) {
            reply("pm FAIL expected: pm test <dim_s> <off_s>, off_s > dim_s > 0");
            return;
        }
        PowerManager::setTestTimeouts(d, o);
    }
    static const char* names[] = {"FULL", "DIMMED", "SCREEN_OFF"};
    int st = (int)PowerManager::getCurrentState();
    DisplayDriver* dd = UICommon::getDisplayDriver();
    replyf("pm state=%s enabled=%d dim=%lu off=%lu deep=%lu idle=%lu bl=%u",
           (st >= 0 && st <= 2) ? names[st] : "?", PowerManager::isEnabled() ? 1 : 0,
           (unsigned long)PowerManager::getDimTimeout(),
           (unsigned long)PowerManager::getSleepTimeout(),
           (unsigned long)PowerManager::getDeepSleepTimeout(),
           (unsigned long)PowerManager::getIdleSeconds(),
           dd ? (unsigned)dd->getBacklight() : 0u);
}

void cmdPanelWifi(char* args) {
    while (*args == ' ') args++;
    if (*args == '\0') {
        char buf[140];
        WebService::describeStation(buf, sizeof(buf));
        reply(buf);
        return;
    }
    if (strcmp(args, "clear") == 0) {
        WebService::clearStation();
        reply("panelwifi cleared");
        return;
    }
    char* sp = strchr(args, ' ');
    if (!sp || sp == args) {
        reply("panelwifi FAIL usage: panelwifi <ssid> <password>");
        return;
    }
    *sp = '\0';
    const char* pw = sp + 1;
    if (strlen(args) > 32 || strlen(pw) > 63) {
        reply("panelwifi FAIL too long");
        return;
    }
    WebService::setStation(args, pw);
    replyf("panelwifi OK ssid=%s pwd_len=%u", args, (unsigned)strlen(pw));
}

void cmdWebPass(char* args) {
    while (*args == ' ') args++;
    if (*args == '\0') {
        replyf("webpass pwd_len=%u", (unsigned)WebService::passwordLength());
        return;
    }
    if (strcmp(args, "clear") == 0) {
        WebService::setWebPassword("");
        reply("webpass cleared");
        return;
    }
    if (strlen(args) > 40) {
        reply("webpass FAIL too long");
        return;
    }
    WebService::setWebPassword(args);
    replyf("webpass OK pwd_len=%u", (unsigned)strlen(args));
}

void cmdI2CScan() {
#if defined(HARDWARE_P4_7) || defined(HARDWARE_P4_101)
    replyf("i2cscan bus SDA=%d SCL=%d", TOUCH_SDA, TOUCH_SCL);
#else
    replyf("i2cscan bus SDA=%d SCL=%d", TOUCH_SDA, TOUCH_SCL);
    Wire.begin(TOUCH_SDA, TOUCH_SCL);
#endif
    int found = 0;
    for (uint8_t addr = 1; addr < 127; addr++) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            replyf("i2cscan found 0x%02X", addr);
            found++;
        }
    }
    replyf("i2cscan done %d", found);
}

void cmdTouch() {
    uint8_t n = 0;
    uint16_t xs[5], ys[5];
    if (!touchReadPoints(&n, xs, ys, 5)) {
        replyf("touch FAIL id=%s", touchProductId());
        return;
    }
    replyf("touch points=%u id=%s", n, touchProductId());
    for (uint8_t i = 0; i < n; i++) {
        replyf("touch point %u %u %u", i, xs[i], ys[i]);
    }
}

void cmdScreen() {
    WalkState st = {nullptr, nullptr, 0, true};
    replyf("screen name=%s", screenName());
    walkAll(st);
    if (st.listed >= 40) reply("screen truncated");
    replyf("screen widgets=%d", st.listed);
}

void cmdClick(const char* query) {
    while (*query == ' ') query++;
    if (!query[0]) {
        reply("click FAIL missing label");
        return;
    }
    WalkState st = {query, nullptr, 0, false};
    walkAll(st);
    if (!st.match) {
        replyf("click FAIL no match %s", query);
        return;
    }
    lv_area_t a;
    lv_obj_get_coords(st.match, &a);
    int x = (int)(a.x1 + a.x2) / 2;
    int y = (int)(a.y1 + a.y2) / 2;
    startHold(x, y, 80);
    replyf("click \"%s\" id=%p at %d %d", labelOf(st.match), (void*)st.match, virt.x1, virt.y1);
}

void cmdBl(const char* args) {
    int level = -1;
    if (sscanf(args, "%d", &level) != 1 || level < 0 || level > 100) {
        reply("bl FAIL expected 0-100");
        return;
    }
    DisplayDriver* drv = UICommon::getDisplayDriver();
    if (!drv) {
        reply("bl FAIL no display");
        return;
    }
    drv->setBacklight((uint8_t)level);
    replyf("bl %d", level);
}

void cmdPerf() {
    replyf("perf fps=%lu flushes=%lu last_px=%lu last_us=%lu",
           (unsigned long)last_fps, (unsigned long)flush_total,
           (unsigned long)last_pixels, (unsigned long)last_flush_us);
}

void cmdWifi() {
    char hosted[80];
    printHosted(hosted, sizeof(hosted));
    if (WiFi.status() == WL_CONNECTED) {
        replyf("wifi PASS ip=%s rssi=%d %s", WiFi.localIP().toString().c_str(), WiFi.RSSI(), hosted);
    } else {
        replyf("wifi SKIP status=%d %s", (int)WiFi.status(), hosted);
    }
}

// machines: list configured machine slots. The Wi-Fi password is never printed, only its length.
void cmdMachines() {
    for (int i = 0; i < MAX_MACHINES; i++) {
        MachineConfig mc;
        if (!MachineConfigManager::getMachine(i, mc)) continue;
        replyf("machines slot=%d name=%s type=%d ssid=%s pwd_len=%u url=%s port=%u", i, mc.name, (int)mc.connection_type,
               mc.ssid, (unsigned)strlen(mc.password), mc.fluidnc_url, (unsigned)mc.websocket_port);
    }
    reply("machines done");
}

// wifiset <slot> <ssid> <password...>
// Writes the SSID and password into an existing machine slot (the same fields the UI saves).
// The password is never echoed or logged by this command.
void cmdWifiSet(const char* args) {
    while (*args == ' ') args++;
    char* end = nullptr;
    long slot = strtol(args, &end, 10);
    if (end == args || slot < 0 || slot >= MAX_MACHINES) { reply("wifiset FAIL usage: wifiset <slot> <ssid> <password>"); return; }
    args = end;
    while (*args == ' ') args++;
    const char* sp = strchr(args, ' ');
    if (!sp || sp == args) { reply("wifiset FAIL usage: wifiset <slot> <ssid> <password>"); return; }
    size_t ssid_len = (size_t)(sp - args);
    const char* pw = sp + 1;
    size_t pw_len = strlen(pw);
    MachineConfig mc;
    if (!MachineConfigManager::getMachine((int)slot, mc)) { reply("wifiset FAIL slot not configured"); return; }
    if (ssid_len >= sizeof(mc.ssid) || pw_len >= sizeof(mc.password)) { reply("wifiset FAIL too long"); return; }
    memset(mc.ssid, 0, sizeof(mc.ssid));
    memcpy(mc.ssid, args, ssid_len);
    memset(mc.password, 0, sizeof(mc.password));
    memcpy(mc.password, pw, pw_len);
    mc.connection_type = CONN_WIFI;
    MachineConfigManager::saveMachine((int)slot, mc);
    MachineConfigManager::reloadMachines();
    replyf("wifiset OK slot=%ld ssid=%s pwd_len=%u", slot, mc.ssid, (unsigned)pw_len);
}

static volatile int s_last_disc_reason = -1;

void reportHostedPins(const char* cmd) {
#if defined(CONFIG_ESP_HOSTED_ENABLED) || defined(CONFIG_ESP_HOSTED_ENABLE_BT_NIMBLE)
    int8_t a, b, c, d, e, f, g;
    hostedGetPins(&a, &b, &c, &d, &e, &f, &g);
    replyf("%s pins clk=%d cmd=%d d0=%d d1=%d d2=%d d3=%d rst=%d", cmd, a, b, c, d, e, f, g);
#else
    (void)cmd;
#endif
}

// wifitest <slot>: connect with the slot's saved credentials and report the result (no password output)
void cmdWifiTest(const char* args) {
    while (*args == ' ') args++;
    int slot = atoi(args);
    MachineConfig mc;
    if (!MachineConfigManager::getMachine(slot, mc)) { reply("wifitest FAIL slot not configured"); return; }
    s_last_disc_reason = -1;
    reportHostedPins("wifitest");
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    WiFi.begin(mc.ssid, mc.password);
    for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) delay(500);
    if (WiFi.status() == WL_CONNECTED) {
        replyf("wifitest PASS ssid=%s ip=%s rssi=%d", mc.ssid, WiFi.localIP().toString().c_str(), WiFi.RSSI());
    } else {
        replyf("wifitest FAIL ssid=%s status=%d disc_reason=%d", mc.ssid, (int)WiFi.status(), (int)s_last_disc_reason);
    }
}

void cmdWifiScan() {
    reportHostedPins("wifiscan");
    WiFi.mode(WIFI_STA);
    int n = WiFi.scanNetworks();
    replyf("wifiscan n=%d", n);
}

void cmdUart() {
    if (!FluidNCClient::isSerialMode()) {
        reply("uart SKIP not open");
        return;
    }
    const char* last = FluidNCClient::getLastStatusReport();
    replyf("uart PASS rx=%lu tx=%lu last=%s",
           (unsigned long)FluidNCClient::getUartBytesReceived(),
           (unsigned long)FluidNCClient::getUartBytesSent(),
           (last && last[0]) ? last : "(none)");
}

void cmdRot(const char* args) {
    while (*args == ' ') args++;
    Preferences prefs;
    if (!args[0]) {
        if (!prefs.begin(PREFS_SYSTEM_NAMESPACE, true)) {
            reply("rot FAIL prefs");
            return;
        }
        unsigned deg = (unsigned)prefs.getUChar("display_rot", 0) * 90;
        prefs.end();
        replyf("rot %u", deg);
        return;
    }
    int deg = -1;
    if (sscanf(args, "%d", &deg) != 1 || (deg != 0 && deg != 180)) {
        reply("rot FAIL expected 0 or 180");
        return;
    }
    if (!prefs.begin(PREFS_SYSTEM_NAMESPACE, false)) {
        reply("rot FAIL prefs");
        return;
    }
    prefs.putUChar("display_rot", deg == 180 ? 2 : 0);
    prefs.end();
    replyf("rot %d", deg);
}

void cmdReboot() {
    reply("reboot");
    Serial.flush();
    delay(200);
    ESP.restart();
}

void cmdFactoryReset() {
    reply("factoryreset");
    Preferences prefs;
    if (prefs.begin(PREFS_NAMESPACE, false)) {
        prefs.clear();
        prefs.end();
    }
    if (prefs.begin(PREFS_SYSTEM_NAMESPACE, false)) {
        prefs.clear();
        prefs.end();
    }
    Serial.flush();
    delay(200);
    ESP.restart();
}

void cmdLog(const char* args) {
    while (*args == ' ') args++;
    if (strcmp(args, "off") == 0) {
        g_serialMuted = true;
        esp_log_level_set("*", ESP_LOG_ERROR);
        reply("log off");
    } else if (strcmp(args, "on") == 0) {
        g_serialMuted = false;
        esp_log_level_set("*", ESP_LOG_INFO);
        reply("log on");
    } else {
        reply("log FAIL expected on or off");
    }
}

void dispatch(char* line) {
    while (*line == ' ') line++;
    char* args = strchr(line, ' ');
    if (args) {
        *args = 0;
        args++;
    } else {
        args = line + strlen(line);
    }
    if (web_origin && webDenied(line)) {
        reply("FAIL not available from the web");
        return;
    }
    if (strcmp(line, "help") == 0) cmdHelp();
    else if (strcmp(line, "info") == 0) cmdInfo();
    else if (strcmp(line, "history") == 0) reply(Reliability::history().c_str());
    else if (strcmp(line, "status") == 0) cmdStatus();
    else if (strcmp(line, "i2cscan") == 0) cmdI2CScan();
    else if (strcmp(line, "touch") == 0) cmdTouch();
    else if (strcmp(line, "screen") == 0) cmdScreen();
    else if (strcmp(line, "click") == 0) cmdClick(args);
    else if (strcmp(line, "bl") == 0) cmdBl(args);
    else if (strcmp(line, "perf") == 0) cmdPerf();
    else if (strcmp(line, "wifi") == 0) cmdWifi();
    else if (strcmp(line, "machines") == 0) cmdMachines();
    else if (strcmp(line, "wifiset") == 0) cmdWifiSet(args);
    else if (strcmp(line, "wifiscan") == 0) cmdWifiScan();
    else if (strcmp(line, "wifitest") == 0) cmdWifiTest(args);
    else if (strcmp(line, "uart") == 0) cmdUart();
    else if (strcmp(line, "log") == 0) cmdLog(args);
    else if (strcmp(line, "rot") == 0) cmdRot(args);
    else if (strcmp(line, "pm") == 0) cmdPm(args);
    else if (strcmp(line, "panelwifi") == 0) cmdPanelWifi(args);
    else if (strcmp(line, "webpass") == 0) cmdWebPass(args);
    else if (strcmp(line, "reboot") == 0) cmdReboot();
    else if (strcmp(line, "factoryreset") == 0) cmdFactoryReset();
    else if (strcmp(line, "release") == 0) {
        if (virt.mode == V_IDLE && !virt.release_next) reply("release ignored");
        else {
            virt.release_next = true;
            virt.mode = V_IDLE;
            reply("release");
        }
    } else if (strcmp(line, "tap") == 0 || strcmp(line, "press") == 0) {
        int x = 0, y = 0;
        if (sscanf(args, "%d %d", &x, &y) != 2) {
            replyf("%s FAIL expected x y", line);
            return;
        }
        bool tap = strcmp(line, "tap") == 0;
        startHold(x, y, tap ? 80 : 0xFFFFFFFF);
        replyf("%s %d %d", line, virt.x1, virt.y1);
    } else if (strcmp(line, "swipe") == 0) {
        int x1, y1, x2, y2, ms;
        if (sscanf(args, "%d %d %d %d %d", &x1, &y1, &x2, &y2, &ms) != 5) {
            reply("swipe FAIL expected x1 y1 x2 y2 ms");
            return;
        }
        startSwipe(x1, y1, x2, y2, (uint32_t)ms);
        replyf("swipe %d %d %d %d %d", virt.x1, virt.y1, virt.x2, virt.y2, (int)virt.dur_ms);
    } else {
        replyf("FAIL unknown command %s", line);
    }
}

}  // namespace diag_detail

using namespace diag_detail;

void diagNoteFlush(uint32_t pixels, uint32_t elapsed_us) {
    flush_total++;
    flush_window++;
    last_pixels = pixels;
    last_flush_us = elapsed_us;
    uint32_t now = millis();
    if (window_start_ms == 0) window_start_ms = now;
    if (now - window_start_ms >= 1000) {
        last_fps = flush_window;
        flush_window = 0;
        window_start_ms = now;
    }
}

bool diagConsumePointer(uint16_t* x, uint16_t* y, bool* pressed) {
    if (virt.release_next) {
        *x = (uint16_t)virt.cur_x;
        *y = (uint16_t)virt.cur_y;
        *pressed = false;
        virt.release_next = false;
        virt.mode = V_IDLE;
        return true;
    }
    if (virt.mode == V_IDLE) return false;

    uint32_t elapsed = millis() - virt.t0;
    int cx = virt.x1;
    int cy = virt.y1;
    if (virt.mode == V_SWIPE) {
        uint32_t dur = virt.dur_ms < 1 ? 1 : virt.dur_ms;
        if (elapsed >= dur) {
            cx = virt.x2;
            cy = virt.y2;
            virt.release_next = true;
        } else {
            cx = virt.x1 + (int)((int32_t)(virt.x2 - virt.x1) * (int32_t)elapsed / (int32_t)dur);
            cy = virt.y1 + (int)((int32_t)(virt.y2 - virt.y1) * (int32_t)elapsed / (int32_t)dur);
        }
    } else if (elapsed >= virt.dur_ms) {
        virt.release_next = true;
    }
    virt.cur_x = cx;
    virt.cur_y = cy;
    *x = (uint16_t)cx;
    *y = (uint16_t)cy;
    *pressed = true;
    return true;
}

void diagMarkDisplay(bool pass, const char* detail) {
    char buf[80];
    snprintf(buf, sizeof(buf), "display %s", detail ? detail : "");
    setMark(mark_display, pass, buf);
}

void diagMarkBacklight(bool pass, const char* detail) {
    char buf[80];
    snprintf(buf, sizeof(buf), "backlight %s", detail ? detail : "");
    setMark(mark_backlight, pass, buf);
}

void diagMarkTouch(bool pass, const char* detail) {
    char buf[80];
    snprintf(buf, sizeof(buf), "touch %s", detail ? detail : "");
    setMark(mark_touch, pass, buf);
}

void diagMarkLvgl(bool pass, const char* detail) {
    char buf[80];
    snprintf(buf, sizeof(buf), "lvgl %s", detail ? detail : "");
    setMark(mark_lvgl, pass, buf);
}

void diagConsoleBegin() {
    console_on = !g_serialMuted;
    if (!console_on) return;
    replyf("banner FluidTouch %s git=%s board=%s", FLUIDTOUCH_VERSION, FLUIDTOUCH_GIT, BOARD_VARIANT);
    replyf("console UART0 115200 cpu=%uMHz type help", (unsigned)getCpuFrequencyMhz());
}

void diagBootSummary() {
    if (!console_on) return;
    cmdStatus();
    reply("ready");
}

void diagConsolePoll() {
    if (web_has) {
        __sync_synchronize();
        char local[160];
        strncpy(local, web_line, sizeof(local) - 1);
        local[sizeof(local) - 1] = '\0';
        web_origin = true;
        dispatch(local);
        web_origin = false;
        web_has = false;
        web_done = true;
    }
    if (!console_on) return;
    while (Serial.available() > 0) {
        char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            line_buf[line_len] = 0;
            if (line_len > 0) dispatch(line_buf);
            line_len = 0;
            continue;
        }
        if (line_len + 1 < sizeof(line_buf)) line_buf[line_len++] = c;
    }
}

bool diagSubmitWeb(char* line) {
    if (!line || line[0] == '\0' || web_has) return false;
    strncpy(web_line, line, sizeof(web_line) - 1);
    web_line[sizeof(web_line) - 1] = '\0';
    web_done = false;
    __sync_synchronize();
    web_has = true;
    for (int i = 0; i < 150 && !web_done; i++) delay(20);
    return web_done;
}

#endif  // ENABLE_DIAG_CONSOLE
