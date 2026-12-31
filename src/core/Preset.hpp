#pragma once
#include "Parameters.hpp"
#include <limits>

namespace sml {
// Portable modulation settings, independent of FL project ownership. No
// instance number, links, Run state, UI preferences or transient history.
// Version 1 uses explicit little-endian fields, never native struct packing.
struct Preset {
    static constexpr unsigned entries=exposedCount+2*(waveCount-1);
    static constexpr size_t size=8+8*entries+4;
    static_assert(entries==36&&sizeof(double)==8&&std::numeric_limits<double>::is_iec559);
    using Bytes=std::array<uint8_t,size>;
    std::array<double,entries> fields{};
    bool legacyOrigin=false;
    static Preset capture(const Parameters& p)noexcept{
        Preset result;
        result.legacyOrigin=p.getFor(LegacyOrigin,Wave::Random)>.5;
        unsigned n=0;
        for(Id id:listed)result.fields[n++]=p.getFor(id,Wave::Random);
        for(unsigned w=1;w<waveCount;++w)for(Id id:{Jitter,Smooth})
            result.fields[n++]=p.getFor(id,Wave(w));
        return result;
    }
    bool valid()const noexcept{
        for(unsigned i=0;i<entries;++i){
            const auto v=fields[i];
            Id id=i<exposedCount?listed[i]:((i-exposedCount)&1?Smooth:Jitter);
            if(!std::isfinite(v)||v<0.||v>1.||std::abs(v-norm(id,v))>1.e-12)return false;
        }
        return true;
    }
    void apply(Parameters& p)const noexcept{
        p.setFor(LegacyOrigin,legacyOrigin,Wave::Random);
        unsigned n=exposedCount;
        for(unsigned w=1;w<waveCount;++w)for(Id id:{Jitter,Smooth})
            p.setFor(id,fields[n++],Wave(w));
        double form=0.;
        for(int i=0;i<exposedCount;++i){
            if(listed[i]==Waveform)form=fields[i];
            else p.setFor(listed[i],fields[i],Wave::Random);
        }
        p.set(Waveform,form);
    }
    static uint32_t checksum(const uint8_t* b)noexcept{
        // Adler-32 catches incomplete edits and accidental file corruption.
        uint32_t x=1,y=0;
        for(size_t n=0;n<size-4;++n){x=(x+b[n])%65521u;y=(y+x)%65521u;}
        return (y<<16)|x;
    }
    Bytes encode()const noexcept{
        Bytes out={'R','E','R','T',1,uint8_t(legacyOrigin),entries,0};
        for(unsigned n=0;n<entries;++n){
            uint64_t bits;std::memcpy(&bits,&fields[n],8);
            for(unsigned i=0;i<8;++i)out[8+n*8+i]=uint8_t(bits>>(i*8));
        }
        const uint32_t code=checksum(out.data());
        for(unsigned i=0;i<4;++i)out[size-4+i]=uint8_t(code>>(i*8));
        return out;
    }
    static bool decode(const void* data,size_t length,Preset& target)noexcept{
        static constexpr uint8_t header[]={'R','E','R','T',1};
        if(!data||length!=size||std::memcmp(data,header,5))return false;
        const auto* bytes=static_cast<const uint8_t*>(data);
        if(bytes[5]>1||bytes[6]!=entries||bytes[7])return false;
        const uint32_t code=checksum(bytes);
        for(unsigned i=0;i<4;++i)if(bytes[size-4+i]!=uint8_t(code>>(i*8)))return false;
        Preset parsed;
        parsed.legacyOrigin=bytes[5]!=0;
        for(unsigned n=0;n<entries;++n){
            uint64_t bits=0;
            for(unsigned i=0;i<8;++i)bits|=uint64_t(bytes[8+n*8+i])<<(8*i);
            std::memcpy(&parsed.fields[n],&bits,8);
        }
        if(!parsed.valid())return false;
        target=parsed;return true;
    }
};
}
