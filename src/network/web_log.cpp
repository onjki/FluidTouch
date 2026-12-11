#include "network/web_log.h"

#include "debug_log.h"

#include <Arduino.h>
#include <esp_log.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static const size_t k_want = 24 * 1024;
static const size_t k_read_max = 20 * 1024;

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static uint8_t* s_buf = nullptr;
static size_t s_cap = 0;
static size_t s_head = 0;
static size_t s_count = 0;
static uint32_t s_seq = 0;
static TaskHandle_t s_skip_task = nullptr;
static vprintf_like_t s_prev_log = nullptr;
static bool s_log_hooked = false;

// HardwareSerial keeps the driver pointer protected. The debug object is the
// global Serial; FluidNC uses a different HardwareSerial, and Serial.end()
// clears the pointer so those writes are not mirrored.
struct UartAccessor : HardwareSerial {
    static uart_t* of(HardwareSerial& serial) {
        return static_cast<UartAccessor&>(serial)._uart;
    }
};

static bool captureUart(uart_t* uart) {
    if (!s_buf || uart == nullptr) return false;
    if (s_skip_task != nullptr && s_skip_task == xTaskGetCurrentTaskHandle()) return false;
    return uart == UartAccessor::of(Serial);
}

extern "C" void __real_uartWrite(uart_t* uart, uint8_t c);
extern "C" void __real_uartWriteBuf(uart_t* uart, const uint8_t* data, size_t len);

extern "C" void __wrap_uartWrite(uart_t* uart, uint8_t c) {
    if (captureUart(uart)) webLogPush(&c, 1);
    __real_uartWrite(uart, c);
}

extern "C" void __wrap_uartWriteBuf(uart_t* uart, const uint8_t* data, size_t len) {
    if (captureUart(uart) && data && len) webLogPush(data, len);
    __real_uartWriteBuf(uart, data, len);
}

void webLogPush(const uint8_t* data, size_t len) {
    if (!s_buf || !data || len == 0) return;
    portENTER_CRITICAL(&s_mux);
    for (size_t i = 0; i < len; i++) {
        s_buf[s_head] = data[i];
        s_head++;
        if (s_head >= s_cap) s_head = 0;
        if (s_count < s_cap) s_count++;
        s_seq++;
    }
    portEXIT_CRITICAL(&s_mux);
}

void webLogClear() {
    if (!s_buf) return;
    portENTER_CRITICAL(&s_mux);
    s_head = 0;
    s_count = 0;
    portEXIT_CRITICAL(&s_mux);
    const char* note = "\n[log cleared]\n";
    webLogPush(reinterpret_cast<const uint8_t*>(note), strlen(note));
}

uint32_t webLogSeq() {
    return s_seq;
}

size_t webLogRead(uint32_t from, uint8_t* dest, size_t max, uint32_t* next) {
    if (!next) return 0;
    if (max > k_read_max) max = k_read_max;
    portENTER_CRITICAL(&s_mux);
    if (!s_buf || s_count == 0 || max == 0) {
        *next = s_seq;
        portEXIT_CRITICAL(&s_mux);
        return 0;
    }
    uint32_t oldest = s_seq - static_cast<uint32_t>(s_count);
    if (static_cast<int32_t>(from - oldest) < 0) from = oldest;
    if (static_cast<int32_t>(from - s_seq) >= 0) {
        *next = s_seq;
        portEXIT_CRITICAL(&s_mux);
        return 0;
    }
    uint32_t avail = s_seq - from;
    if (avail > max) {
        from = s_seq - static_cast<uint32_t>(max);
        avail = static_cast<uint32_t>(max);
    }
    size_t start = (s_head + s_cap - static_cast<size_t>(s_seq - from)) % s_cap;
    size_t n = static_cast<size_t>(avail);
    for (size_t i = 0; i < n; i++) {
        dest[i] = s_buf[(start + i) % s_cap];
    }
    *next = from + static_cast<uint32_t>(n);
    portEXIT_CRITICAL(&s_mux);
    return n;
}

void webLogMirrorf(const char* fmt, ...) {
    char buf[560];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    size_t use = static_cast<size_t>(n);
    if (use >= sizeof(buf)) {
        use = sizeof(buf) - 1;
        buf[use - 1] = '\n';
    }
    if (!g_serialMuted) {
        s_skip_task = xTaskGetCurrentTaskHandle();
        Serial.write(reinterpret_cast<const uint8_t*>(buf), use);
        s_skip_task = nullptr;
    }
    webLogPush(reinterpret_cast<const uint8_t*>(buf), use);
}

static int webLogVprintf(const char* fmt, va_list ap) {
    char buf[256];
    va_list copy;
    va_copy(copy, ap);
    int n = vsnprintf(buf, sizeof(buf), fmt, copy);
    va_end(copy);
    if (n > 0) {
        size_t use = static_cast<size_t>(n);
        if (use >= sizeof(buf)) use = sizeof(buf) - 1;
        webLogPush(reinterpret_cast<const uint8_t*>(buf), use);
    }
    if (!s_prev_log) return n;
    s_skip_task = xTaskGetCurrentTaskHandle();
    int wrote = s_prev_log(fmt, ap);
    s_skip_task = nullptr;
    return wrote;
}

void webLogInit() {
    if (!s_buf) {
        s_buf = static_cast<uint8_t*>(heap_caps_malloc(k_want, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        s_cap = s_buf ? k_want : 0;
        if (!s_buf) {
            s_buf = static_cast<uint8_t*>(heap_caps_malloc(8 * 1024, MALLOC_CAP_8BIT));
            s_cap = s_buf ? 8 * 1024 : 0;
        }
    }
    if (!s_log_hooked) {
        s_prev_log = esp_log_set_vprintf(webLogVprintf);
        s_log_hooked = true;
    }
}
