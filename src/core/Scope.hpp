#pragma once
#include "Random.hpp"
namespace sml {
// The display has a fixed time axis. Changing the speed only affects samples
// entering at the right edge. No material from before a change is stretched.
// One 4 KiB ring, no per-view history or audio buffers. A point carries a
// 15-bit millisecond time and either a 12-bit value or two 8-bit band edges.
struct Scope {
    static constexpr unsigned capacity=1024,interval=3,windowMs=3000;
    static constexpr double seconds=windowMs*.001;
    static constexpr unsigned bits=12,payload=17;
    static constexpr uint32_t maximum=(1u<<bits)-1,mask=(1u<<(32-payload))-1;
    static constexpr int bandFlag=1<<16,stairFlag=1<<12;
    static_assert((capacity-2)*interval>windowMs&&mask/2>windowMs+250);
    static int level(double v)noexcept{return int(std::lround(maximum*std::clamp(v,0.,1.)));}
    // At two canvas pixels per period even a continuous stroke would
    // overlap itself. Show its extent, never a spurious slow alias of it.
    // Preserve sampled history for jitter, filters, holds and random modes.
    static bool dense(const Config& c,double hz)noexcept{
        return hz>=84.&&hasShape(c.wave)&&!c.hold&&c.smooth==0.&&c.jitter==0.;
    }
    static int envelope(const Config& c)noexcept{
        int a=int(std::lround(scale(c,0.)*255.)),b=int(std::lround(scale(c,1.)*255.));
        if(a>b)std::swap(a,b);
        return a==b?level(scale(c,0.)):bandFlag|(a<<8)|b;
    }
    static int code(const Config& c,double hz,double signal)noexcept{
        if(dense(c,hz))return envelope(c);
        const bool stair=c.smooth==0.&&(hardEdges(c.wave,c.legacyOrigin)||c.steps>0);
        return level(signal)|(stair?stairFlag:0);
    }
    std::array<std::atomic<uint32_t>,capacity> data;
    std::atomic<uint32_t> cursor{0},changes{0};
    Scope(){for(auto& x:data)x.store(0,std::memory_order_relaxed);}
    void clear()noexcept{
        cursor.store(0);
        changes.fetch_add(1,std::memory_order_release);
    }
    void write(double when,int v,unsigned step=interval)noexcept{
        const uint64_t t=uint64_t(when*1000);
        uint32_t n=cursor.load(std::memory_order_relaxed);
        const uint32_t word=(uint32_t(t)<<payload)|uint32_t(v);
        bool change=true;
        if(n){
            const auto prior=data[(n-1)%capacity].load(std::memory_order_relaxed);
            const unsigned age=(uint32_t(t)-(prior>>payload))&mask;
            change=((prior^word)&((1u<<payload)-1))!=0;
            // Keep a clock anchor within each 250 ms of constant output.
            if(!change&&age<250)return;
            if(age<step&&t>=age&&t/step==(t-age)/step)--n;
        }
        data[n%capacity].store(word,std::memory_order_release);
        if(++n==0)n=capacity;
        cursor.store(n,std::memory_order_release);
        if(change)changes.fetch_add(1,std::memory_order_release);
    }
    template<class F>void backwards(uint64_t now,F visit)const{
        auto n=cursor.load(std::memory_order_acquire);
        unsigned limit=std::min(n,capacity),prior=0;
        for(unsigned j=0;j<limit;++j){
            auto x=data[(n-1-j)%capacity].load(std::memory_order_acquire);
            unsigned age=(uint32_t(now)-(x>>payload))&mask;
            if(age>mask/2||age<prior)continue;
            if(!visit(age,int(x&((1u<<payload)-1))))break;
            prior=age;
        }
    }
    // Walk from right to left. Emit one rectangle per constant band,
    // ending the previous polyline at the boundary instead of joining it
    // through the band. Missing history is never drawn as an old hold.
    template<class F,class B>int trace(uint64_t now,double span,bool smooth,F vertex,B band)const{
        const double length=std::max(1.,span*1000.);
        int right=-1,prior=-1;
        unsigned start=0;
        double bandRight=1.;
        auto xAt=[&](unsigned t){return std::max(0.,1.-t/length);};
        auto finishBand=[&](double x){
            band(x,bandRight,(prior>>8)&255,prior&255);
        };
        backwards(now,[&](unsigned age,int value){
            if(prior<0){
                prior=right=value;
                if(!(value&bandFlag))vertex(1.,value&maximum);
            }else if(value!=prior){
                const double x=xAt(start);
                if(prior&bandFlag)finishBand(x);
                else vertex(x,prior&maximum);
                if(value&bandFlag)bandRight=x;
                else if(!smooth||(prior&(bandFlag|stairFlag))||age-start>24)vertex(x,value&maximum);
                prior=value;
            }
            start=age;
            return age<length;
        });
        if(prior<0)return -1;
        if(prior&bandFlag)finishBand(xAt(start));
        else vertex(xAt(start),prior&maximum);
        return right&bandFlag?-1:int(right&maximum);
    }
    template<class F>int trace(uint64_t now,double span,bool smooth,F vertex)const{
        return trace(now,span,smooth,vertex,[](double,double,int,int){});
    }
};
static_assert(sizeof(Scope)<=4128);
}
