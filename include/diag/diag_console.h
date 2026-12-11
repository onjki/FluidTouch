#ifndef DIAG_CONSOLE_H
#define DIAG_CONSOLE_H

#include <stdint.h>
#include <stdbool.h>

// Record this boot's esp_reset_reason() in the serial log and the web log
// ring. A panic, watchdog, or brownout is also kept in RTC memory and NVS
// so it is still available after the next reboot. Safe to call once, after
// webLogInit().
void diagRecordReset();
const char* diagThisResetReason();
const char* diagLastPanicReason();

// Line-oriented test console on the debug UART (UART0 / CH340, 115200).
// Enabled with -DENABLE_DIAG_CONSOLE=1. Every reply line starts with "DIAG: ".
// The console injects pointer events into LVGL. It never writes FluidNC.
#ifndef ENABLE_DIAG_CONSOLE
#define ENABLE_DIAG_CONSOLE 0
#endif

#if ENABLE_DIAG_CONSOLE

void diagConsoleBegin();
void diagConsolePoll();
void diagBootSummary();
void diagNoteFlush(uint32_t pixels, uint32_t elapsed_us);
// Returns true while a synthetic pointer sample should replace the touch panel.
bool diagConsumePointer(uint16_t* x, uint16_t* y, bool* pressed);

void diagMarkDisplay(bool pass, const char* detail);
void diagMarkBacklight(bool pass, const char* detail);
void diagMarkTouch(bool pass, const char* detail);
void diagMarkLvgl(bool pass, const char* detail);

// Run one console line from the web task. Pointer injection, factory reset,
// wifiset and wifitest are refused. Returns false if the console is busy.
bool diagSubmitWeb(char* line);

#else

inline void diagConsoleBegin() {}
inline void diagConsolePoll() {}
inline void diagBootSummary() {}
inline void diagNoteFlush(uint32_t, uint32_t) {}
inline bool diagConsumePointer(uint16_t*, uint16_t*, bool*) { return false; }
inline void diagMarkDisplay(bool, const char*) {}
inline void diagMarkBacklight(bool, const char*) {}
inline void diagMarkTouch(bool, const char*) {}
inline void diagMarkLvgl(bool, const char*) {}
inline bool diagSubmitWeb(char*) { return false; }

#endif

#endif
