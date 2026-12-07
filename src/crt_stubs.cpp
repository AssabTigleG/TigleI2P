#include <stddef.h>

extern "C" {
void* __cdecl memset(void* dst, int val, size_t count);
void* __cdecl memcpy(void* dst, const void* src, size_t count);
}

#pragma function(memset)
extern "C" void* __cdecl memset(void* dst, int val, size_t count) {
    auto* p = static_cast<unsigned char*>(dst);
    unsigned char byteVal = static_cast<unsigned char>(val);
    while (count--) {
        *p++ = byteVal;
    }
    return dst;
}

#pragma function(memcpy)
extern "C" void* __cdecl memcpy(void* dst, const void* src, size_t count) {
    auto* d = static_cast<unsigned char*>(dst);
    const auto* s = static_cast<const unsigned char*>(src);
    while (count--) {
        *d++ = *s++;
    }
    return dst;
}
