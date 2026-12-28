#pragma once
#include <cstdint>
#include <CoreFoundation/CoreFoundation.h>

// The FL macOS host passes an NSView*, a 32-bit Delphi LongBool and the
// native IStream method table. Only the first five stream slots are used.
// Match the macOS declarations in fpsdk. No Objective-C BOOL in this ABI.
namespace fl {
using Window = void*;
using Switch = int32_t;
using ByteCount = unsigned long;
struct Stream {
    virtual void QueryInterface() = 0;
    virtual ByteCount AddRef() = 0;
    virtual ByteCount Release() = 0;
    virtual long Read(void*,ByteCount,ByteCount*) = 0;
    virtual long Write(const void*,ByteCount,ByteCount*) = 0;
};
inline bool failed(long result) noexcept {return int32_t(result)<0;}
inline constexpr int platformFlags=1<<27; // FPF_MacNeedsNSView
inline bool validCaption(const char* data,size_t bytes)noexcept{
    auto text=CFStringCreateWithBytes(kCFAllocatorDefault,reinterpret_cast<const UInt8*>(data),
                                     CFIndex(bytes),kCFStringEncodingUTF8,false);
    if(!text)return false;
    CFRelease(text);return true;
}
}
