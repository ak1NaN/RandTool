#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#if !defined(_WIN32)
#include <strings.h>
#endif
namespace sml {
inline bool iequal(const char* a,const char* b)noexcept{
#if defined(_WIN32)
    return _stricmp(a,b)==0;
#else
    return strcasecmp(a,b)==0;
#endif
}
constexpr double pi=3.14159265358979323846;
// A new device and the Default preset use the same values on every lane.
constexpr uint32_t defaultSeed=67;
// Stable IDs from the prototype. Empty IDs are not exposed or automated.
enum Id:unsigned {Rate=1,Sync,Division,Boost,Depth,Offset,Phase,LegacyOrigin=8,Jitter=10,Smooth,Seed,Hold,Bypass=17,
                  Minimum=19,Maximum,Waveform,Skew,PulseWidth,Repeat,WaveShape,Steps,Count};
constexpr int originalCount=14;
constexpr Id listed[]={Rate,Sync,Division,Boost,Depth,Offset,Phase,Jitter,Smooth,Seed,Hold,Minimum,Maximum,Bypass,
                       Waveform,Skew,PulseWidth,Repeat,WaveShape,Steps};
constexpr int exposedCount=int(sizeof(listed)/sizeof(listed[0]));
enum class Wave : unsigned {Random,Sine,Triangle,Square,Up,Down,Bin,Stray,Glider,Count};
constexpr unsigned waveCount=unsigned(Wave::Count);
constexpr Wave defaultWave=Wave::Sine;
constexpr const char* waves[waveCount]={"Random","Sine","Triangle","Square","Up","Down","Bin","Stray","Glider"};
constexpr bool hasSeed(Wave w)noexcept{return w==Wave::Random||w>=Wave::Bin;}
constexpr bool hasSkew(Wave w)noexcept{return w==Wave::Triangle||w==Wave::Up||w==Wave::Down;}
constexpr bool hasShape(Wave w)noexcept{return !hasSeed(w);}
constexpr bool hasSteps(Wave w)noexcept{return w!=Wave::Random&&w!=Wave::Bin&&w!=Wave::Square;}
constexpr bool stepped(Wave w,bool legacy=false)noexcept{
    return w==Wave::Random||w==Wave::Bin||(legacy&&w==Wave::Stray);
}
constexpr bool hardEdges(Wave w,bool legacy=false)noexcept{return stepped(w,legacy)||w==Wave::Square;}
inline Wave waveAt(double n)noexcept{
    return std::isfinite(n)?Wave(unsigned(std::clamp(n,0.,1.)*(waveCount-1)+.5)):Wave::Random;
}
constexpr bool exposed(unsigned p){
    for(Id i:listed)if(p==i)return true;
    return false;
}
struct DivisionOption {const char* label; double quarters;};
constexpr DivisionOption divisions[]={
    {"1/64",1./16},{"1/48",1./12},{"1/32",1./8},{"1/24",1./6},{"1/16",.25},{"1/12",1./3},
    {"1/8",.5},{"1/6",2./3},{"3/16",.75},{"1/4",1},{"5/16",1.25},{"1/3",4./3},
    {"3/8",1.5},{"1/2",2},{"3/4",3},{"1",4},{"1.5",6},{"2",8},{"3",12},{"4",16},
    {"6",24},{"8",32},{"16",64},{"32",128}
};
constexpr int divCount=sizeof(divisions)/sizeof(divisions[0]);
inline double rateN(double hz){return std::pow(std::clamp(hz/40.,0.,1.),3./8.);}
struct Spec {const char* name;const char* unit;int n;double start;};
inline const Spec specs[Count]={
    {},{"Rate","Hz",0,rateN(1.)},{"Time Mode","",1,0},{"Sync Rate","",divCount-1,15./23},
    {"Rate x10","",1,0},{"Depth","%",0,1.},{"Offset","%",200,.5},{"Phase","%",100,0},{},{},
    {"Jitter","%",100,0},{"Smooth","%",100,0},{"Seed","",65535,defaultSeed/65535.},{"Hold","",1,0},
    {},{},{},{"Bypass","",1,0},{},{"Min","%",0,0},{"Max","%",0,1},
    {"Waveform","",int(waveCount)-1,unsigned(defaultWave)/double(waveCount-1)},{"Legacy Skew","%",200,.5},{"Pulse Width","%",92,.5},
    {"Repeat","",1,0.},{"Shape","%",0,.5},{"Steps","",24,0.}
};
inline double norm(Id id,double n)noexcept{
    if(!std::isfinite(n))return specs[id].start;
    n=std::clamp(n,0.,1.);int steps=specs[id].n;
    return steps?std::round(n*steps)/steps:n;
}
inline double plain(Id id,double v)noexcept{
    double n=norm(id,v);
    switch(id){
        case Rate:return 40.*std::pow(n,8./3.);
        case Depth:case Minimum:case Maximum:return n*100.;
        case WaveShape:return 200.*n-100.;
        case Steps:return n>0.?25.-std::round(n*24.):0.;
        case Skew:case Offset:return std::round(200.*n)-100.;
        case PulseWidth:return 4.+std::round(92.*n);
        default:return std::round(n*specs[id].n);
    }
}
inline double fromPlain(Id id,double x)noexcept{
    if(!std::isfinite(x))return specs[id].start;
    switch(id){
        case Rate:return rateN(x);
        case Depth:case Minimum:case Maximum:return norm(id,x*.01);
        case Steps:return x>=.5?norm(id,(25.-std::clamp(x,1.,24.))/24.):0.;
        case WaveShape:case Skew:case Offset:return norm(id,(x+100.)*.005);
        case PulseWidth:return norm(id,(x-4.)/92.);
        default:return specs[id].n?norm(id,x/specs[id].n):0.;
    }
}
inline void format(Id id,double n,char* dest,size_t cap){
    double x=plain(id,n);
    if(id==Waveform)std::snprintf(dest,cap,"%s",waves[int(x)]);
    else if(id==Division)std::snprintf(dest,cap,"%s",divisions[int(x)].label);
    else if(id==Sync)std::snprintf(dest,cap,"%s",x?"Sync":"Hz");
    else if(specs[id].n==1)std::snprintf(dest,cap,"%s",x?"On":"Off");
    else if(id==Steps&&x==0.)std::snprintf(dest,cap,"Off");
    else if(id==Rate)std::snprintf(dest,cap,"%.7g",x);
    else std::snprintf(dest,cap,specs[id].n?"%.0f":"%.2f",x);
}
inline bool parse(Id id,const char* s,double& out){
    if(!s||!*s)return false;
    if(id==Waveform||id==Division||id==Steps||specs[id].n==1)for(int i=0;i<=specs[id].n;++i){
        double v=double(i)/specs[id].n;
        char t[64]={};format(id,v,t,sizeof(t));
        if(iequal(s,t)){out=v;return true;}
    }
    char* end=nullptr;double x=std::strtod(s,&end);
    if(s==end||!std::isfinite(x))return false;
    while(*end==' ')++end;
    if(*end&&!iequal(end,specs[id].unit))return false;
    out=fromPlain(id,x);return true;
}
using Values=std::array<double,Count>;
struct Parameters {
    std::array<std::atomic<double>,Count> fields;
    // Random uses its original fields. Each other wave has a separate
    // Jitter/Smooth pair so a switch cannot carry noise to the new curve.
    std::array<std::array<std::atomic<double>,2>,waveCount-1> texture;
    Parameters(){
        for(unsigned i=0;i<Count;i++)fields[i].store(specs[i].start);
        for(auto& pair:texture)for(auto& v:pair)v.store(0.);
    }
    Wave active()const noexcept{return waveAt(fields[Waveform].load(std::memory_order_relaxed));}
    void setFor(Id p,double n,Wave w)noexcept{
        auto& value=(w!=Wave::Random&&(p==Jitter||p==Smooth))?texture[unsigned(w)-1][p-Jitter]:fields[p];
        value.store(norm(p,n),std::memory_order_relaxed);
    }
    double getFor(Id p,Wave w)const noexcept{
        const auto& v=(w!=Wave::Random&&(p==Jitter||p==Smooth))?texture[unsigned(w)-1][p-Jitter]:fields[p];
        return v.load(std::memory_order_relaxed);
    }
    void set(Id p,double n)noexcept{if(exposed(p))setFor(p,n,(p==Smooth||p==Jitter)?active():Wave::Random);}
    double get(Id p)const noexcept{return exposed(p)?getFor(p,(p==Smooth||p==Jitter)?active():Wave::Random):0.;}
    Values snapshot()const noexcept{
        Values v{};
        v[LegacyOrigin]=fields[LegacyOrigin].load(std::memory_order_relaxed);
        v[Waveform]=fields[Waveform].load(std::memory_order_relaxed);
        const auto w=waveAt(v[Waveform]);
        for(Id id:listed)if(id!=Waveform)v[id]=getFor(id,w);
        return v;
    }
};
static_assert(std::atomic<double>::is_always_lock_free);
struct Config {
    bool sync=false,fast=false,hold=false,bypassed=false,evolving=true,repeat=false,legacyOrigin=false;
    int steps=0;
    double bend=0.,exponent=1.;
    int division=15;uint32_t seed=defaultSeed;
    Wave wave=defaultWave;
    double skew=0.,pulse=.5;
    double rate=1,depth=1,offset=0,phase=0,jitter=0,smooth=0,lo=0,hi=1;
    explicit Config(const Values& v,bool continuing=true):evolving(continuing){
        legacyOrigin=v[LegacyOrigin]>.5;
        sync=v[Sync]>.5;fast=!sync&&v[Boost]>.5;hold=v[Hold]>.5;bypassed=v[Bypass]>.5;
        division=int(plain(Division,v[Division]));seed=uint32_t(plain(Seed,v[Seed]));
        rate=plain(Rate,v[Rate])*(fast?10.:1.);
        depth=v[Depth];offset=v[Offset]*2.-1.;phase=v[Phase];jitter=v[Jitter];smooth=.200*v[Smooth];
        lo=v[Minimum];hi=v[Maximum];
        wave=waveAt(v[Waveform]);skew=2.*v[Skew]-1.;pulse=.04+.92*v[PulseWidth];
        bend=hasShape(wave)?plain(WaveShape,v[WaveShape])*.01:0.;
        exponent=1./(1.-.95*std::abs(bend));
        steps=hasSteps(wave)?int(plain(Steps,v[Steps])):0;
        repeat=hasSeed(wave)&&v[Repeat]>.5;
    }
    double beats(double bar=4.)const noexcept{
        double n=divisions[division].quarters;
        return n>=4.?n*.25*bar:n;
    }
    double hz(double bpm,double bar=4.)const noexcept{return sync?bpm/(60.*beats(bar)):rate;}
    double jitterHz()const noexcept{return evolving?100.*jitter:10.;}
};
}
