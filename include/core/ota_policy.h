#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace OtaPolicy {
inline uint32_t read32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 |
           uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
inline unsigned read16(const uint8_t* p) { return p[0] | unsigned(p[1]) << 8; }

// ESP application image (24 byte header, segment headers, aligned checksum,
// appended SHA-256). The board tag must be in mapped application data.
inline const char* validate(const uint8_t* data, size_t n, unsigned chip, unsigned revision,
                            const char* tag, size_t tagBytes) {
    if (n < 32+256+32 || data[0]!=0xe9 || !data[1] || data[1]>16 ||
        data[23]!=1 || read32(data+32)!=0xabcd5432)
        return "Expected a FluidTouch application with an appended SHA-256";
    if (read16(data+12)!=chip) return "Wrong ESP processor";
    const unsigned minRev=read16(data+15), maxRev=read16(data+17);
    if (revision<minRev || (maxRev && maxRev!=65535 && revision>maxRev))
        return "Incompatible chip revision";
    size_t pos=24;
    bool match=false;
    for (unsigned i=0;i<data[1];++i) {
        if (n-pos<8) return "Truncated image";
        size_t len=read32(data+pos+4);
        pos+=8;
        if (len>n-pos || (!i && len<256)) return "Invalid image segment";
        if (i==0 && tagBytes && len>=256+tagBytes) {
            for (size_t j=256;j<=len-tagBytes;++j) {
                if (data[pos+j]==uint8_t(tag[0]) && !memcmp(data+pos+j,tag,tagBytes)) {
                    match=true;
                    break;
                }
            }
        }
        pos+=len;
    }
    if (n-pos != 16-(pos%16)+32) return "Truncated image or unexpected trailing data";
    if (!match) return "Wrong panel or missing FluidTouch target tag";
    return nullptr;
}

struct Trial {
    uint32_t start=0, last=0, passes=0;
    bool healthy(uint32_t now) {
        if (!passes || now-last>2000) { start=now; passes=0; }
        last=now;
        ++passes;
        return passes>=100 && now-start>=30000;
    }
};
struct History {
    uint32_t total;
    char events[8][112];
    void add(const char* text) {
        char* dest=events[total++%8];
        strncpy(dest,text,111);
        dest[111]=0;
    }
    unsigned count() const {return total<8 ? total : 8;}
    const char* newest(unsigned i) const {return events[(total-1-i)%8];}
};
}
