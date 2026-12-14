#include "core/ota_policy.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <vector>
#include <iterator>
using namespace OtaPolicy;
static constexpr char tag[]="FT-OTA-v1:elecrow-crowpanel-101-p4:end";
static const char* check(const std::vector<uint8_t>& b) {
    return validate(b.data(),b.size(),18,103,tag,sizeof(tag));
}
int main(int argc,char** argv) {
    std::vector<uint8_t> b(32+512+16+32);
    b[0]=0xe9;b[1]=1;b[12]=18;b[23]=1;b[29]=2;
    b[32]=0x32;b[33]=0x54;b[34]=0xcd;b[35]=0xab;
    if (argc>1) {
        std::ifstream stream(argv[1],std::ios::binary);
        assert(stream);
        b.assign(std::istreambuf_iterator<char>(stream),std::istreambuf_iterator<char>());
        assert(b.size()>1000);
    }
    // Structural fixture only. SHA-256 is checked separately on device.
    assert(check(b));
    memcpy(b.data()+320,tag,sizeof(tag));
    assert(!check(b));
    auto test=b;test[12]=9;assert(check(test));
    test=b;test[15]=44;test[16]=1;assert(check(test));
    test=b;test[17]=102;test[18]=0;assert(check(test));
    test=b;test[23]=0;assert(check(test));
    test=b;test[32]=0;assert(check(test));
    test=b;test[320+sizeof(tag)-1]='X';assert(check(test));
    test=b;test[31]=0xff;assert(check(test));
    test=b;test.push_back(0);assert(check(test));
    test=b;test.pop_back();assert(check(test));
    for(size_t i=0;i<350;++i)assert(validate(b.data(),i,18,103,tag,sizeof(tag)));
    Trial t;
    for(unsigned i=0;i<30000;i+=10)assert(!t.healthy(i));
    assert(t.healthy(30000));
    assert(!t.healthy(40000));
    Trial wrap;
    for(unsigned i=0;i<30000;i+=100)assert(!wrap.healthy(0xfffff000u+i));
    assert(wrap.healthy(0xfffff000u+30000));
    History h{};
    for(unsigned i=0;i<17;i++){char s[8];snprintf(s,sizeof(s),"%u",i);h.add(s);}
    assert(h.total==17 && h.count()==8 && !strcmp(h.newest(0),"16") && !strcmp(h.newest(7),"9"));
    puts("Image bounds, target, revision, clock wrap, stalls and history passed");
}
