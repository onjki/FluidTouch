#ifndef WEB_LOG_H
#define WEB_LOG_H

#include <stddef.h>
#include <stdint.h>

// RAM ring of bytes that were written to the debug UART, plus ESP-IDF log
// lines. Writes never touch the network and never wait on a client.
void webLogInit();
void webLogPush(const uint8_t* data, size_t len);
void webLogClear();

// Copy the newest bytes after `from` (a sequence number). A client that is
// too far behind, or that passes 0, receives the tail of the ring.
// `*next` is the sequence number just past the copied bytes.
size_t webLogRead(uint32_t from, uint8_t* dest, size_t max, uint32_t* next);
uint32_t webLogSeq();

// One formatted line into the ring. Also printed on Serial when the debug
// UART is not muted, so a UART connect trace shows up remotely even while
// the S3 build has Serial stopped for FluidNC.
void webLogMirrorf(const char* fmt, ...);

#endif
