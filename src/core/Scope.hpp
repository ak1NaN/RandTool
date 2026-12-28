#pragma once
#include "Random.hpp"
namespace sml {
// The history is for drawing only. One writer (the control clock), any number
// of readers. No audio and no queue of MIDI events are retained. One 32-bit
// word holds a 20-bit millisecond stamp and a 12-bit display level. Even
// identical values get anchors within 250 ms, well inside half a wrap.
struct Scope {
    static constexpr unsigned capacity=1024;
    static constexpr unsigned bits=12;
    static constexpr uint32_t maximum=(1u<<bits)-1,mask=(1u<<(32-bits))-1;
    static int level(double v)noexcept{return int(std::lround(maximum*std::clamp(v,0.,1.)));}
    std::array<std::atomic<uint32_t>,capacity> data;
    std::atomic<uint64_t> latest{0},first{0};
    std::atomic<uint32_t> cursor{0},changes{0};
    Scope(){for(auto& x:data)x.store(0,std::memory_order_relaxed);}
    static double span(double hz,Wave wave=Wave::Random)noexcept{
        return std::clamp((hasSeed(wave)?6.:2.)/std::max(hz,.01),hasSeed(wave)?.36:.12,7.8);
    }
    static unsigned granularity(double hz,Wave wave=Wave::Random)noexcept{
        return unsigned(std::ceil(span(hz,wave)));
    }
    void clear()noexcept{
        cursor.store(0);latest.store(0);first.store(0);
        changes.fetch_add(1,std::memory_order_release);
    }
    void write(double when,int v,unsigned step=8)noexcept{
        const uint64_t t=uint64_t(when*1000);
        uint32_t n=cursor.load(std::memory_order_relaxed);
        const uint32_t word=(uint32_t(t)<<bits)|(uint32_t(v)&maximum);
        bool change=true;
        if(n){
            const auto prior=data[(n-1)%capacity].load(std::memory_order_relaxed);
            const unsigned age=(uint32_t(t)-(prior>>bits))&mask;
            change=(prior&maximum)!=(word&maximum);
            // An occasional anchor spans counter wraps during long holds.
            // Identical anchors do not wake the renderer.
            if(!change&&age<250)return;
            if(age<step&&t>=age&&t/step==(t-age)/step)--n;
        }else first.store(t,std::memory_order_relaxed);
        data[n%capacity].store(word,std::memory_order_release);
        latest.store(t,std::memory_order_relaxed);
        if(++n==0)n=capacity;
        cursor.store(n,std::memory_order_release);
        if(change)changes.fetch_add(1,std::memory_order_release);
    }
    template<class F>void backwards(uint64_t now,F visit)const{
        auto n=cursor.load(std::memory_order_acquire);
        unsigned limit=std::min(n,capacity),prior=0;
        for(unsigned j=0;j<limit;++j){
            auto x=data[(n-1-j)%capacity].load(std::memory_order_acquire);
            unsigned age=(uint32_t(now)-(x>>bits))&mask;
            if(age>mask/2||age<prior)continue;
            if(!visit(age,int(x&maximum)))break;
            prior=age;
        }
    }
    int at(uint64_t t)const{
        uint64_t mostRecent=latest.load();
        if(t<first.load()||t>mostRecent+24)return -1;
        int value=-1;
        backwards(std::max(mostRecent,t),[&](unsigned age,int v){
            if(age+t<mostRecent)return true;
            value=v;return false;
        });
        return value;
    }
    // Visit vertices from the right edge to the left, in normalized space.
    // Long runs of identical values become a single horizontal segment.
    template<class F>int trace(uint64_t now,double seconds,bool smooth,F vertex)const{
        const double length=std::max(1.,seconds*1000.);
        int right=-1,prior=-1;
        unsigned start=0;
        backwards(now,[&](unsigned age,int value){
            if(prior<0){
                prior=right=value;
                vertex(1.,value);
            }else if(value!=prior){
                const double x=std::max(0.,1.-start/length);
                vertex(x,prior);
                if(!smooth||age-start>24)vertex(x,value);
                prior=value;
            }
            start=age;
            return age<length;
        });
        if(prior>=0)vertex(0.,prior);
        return right;
    }
};
static_assert(sizeof(Scope)<=4128);
}
