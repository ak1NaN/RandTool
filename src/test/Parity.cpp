// Record what the actual Windows or macOS plugin sends to a minimal FL host.
// Build without NDEBUG. See Build-Mac.sh for the original 1.5.1 parity checksum.
#include "../Engine.hpp"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#ifdef __APPLE__
#include "macOS/MemoryStream.hpp"
#include <dlfcn.h>
#else
#include <objbase.h>
#endif
#ifdef NDEBUG
#error Parity requires assertions
#endif
namespace {
using fl::Word;
using Factory=fl::Effect* (*)(fl::Host*,Word);
struct Host final : fl::Host{
    double position=0;
    uint32_t output=UINT32_MAX;
    unsigned events=0;
    Word Dispatcher(Word tag,Word code,Word index,Word ptr)override{
        assert(tag==42&&code==fl::MixingTime&&index==0&&ptr);
        *reinterpret_cast<fl::Time*>(ptr)={position,0};return 0;
    }
    void OnParamChanged(Word,int,int)override{assert(false);}
    void OnHint(Word,const char*)override{assert(false);}
    void OnControllerChanged(Word tag,Word route,Word value)override{
        assert(tag==42&&route==0&&value>=0&&value<=65536&&output==UINT32_MAX);
        ++events;output=uint32_t(value);
    }
};
int bits(float f){int b;std::memcpy(&b,&f,sizeof b);return b;}
void load(fl::Effect* fx,run::Saved state){
#ifdef __APPLE__
    auto* s=new IStream;
#else
    IStream* s=nullptr;
    assert(CreateStreamOnHGlobal(nullptr,TRUE,&s)==S_OK&&s);
#endif
    ULONG n=0;
    assert(s->Write(&state,sizeof state,&n)==S_OK&&n==sizeof state);
#ifdef __APPLE__
    s->rewind();
#else
    LARGE_INTEGER zero{};
    assert(s->Seek(zero,STREAM_SEEK_SET,nullptr)==S_OK);
#endif
    fx->SaveRestoreState(s,0);s->Release();
}
unsigned runCase(Factory make,int k,FILE* out){
    using namespace sml;
    Host h{};
    auto* fx=make(&h,42);
    assert(fx&&fx->info->controllers==1&&fx->info->params==sml::exposedCount);
    run::Saved s{};s.number=0;s.run=1;
    auto set=[&](Id id,uint32_t val){s.values[run::parameterIndex(id)]=val;};
    // Integer settings ensure the two runners pass exactly the same input.
    set(Sync,k<96?65536:0);set(Division,((k%24)*65536+11)/23);
    set(Rate,k==96?0:k==127?65536:(k*21127u)&65535u);
    set(Boost,k&1?65536:0);set(Depth,k%4?65536:43179);
    set(Offset,k%3?32768:40200);set(Phase,k<24?0:k*11351u&65535u);
    set(Jitter,k%3==1?0:k*26501u&65535u);set(Smooth,k%4<2?0:k*11081u&65535u);
    set(Seed,(k*7919u+13)&65535u);set(Minimum,k%7?0:63145);set(Maximum,k%7?65536:5187);
    load(fx,s);
    const int ppqs[]={48,96,192,384,960};
    const int ppq=ppqs[(k/7)%5],sr=k%3==0?44100:k%3==1?48000:96000;
    fl::TimeSig ts{k%5==0?12:16,4,ppq};
    fx->Dispatcher(fl::SetTimeSig,0,reinterpret_cast<Word>(&ts));
    fx->Dispatcher(fl::SetSampleRate,0,sr);
    fx->Dispatcher(fl::SetPlaying,0,1);
    auto change=[&](Id id,int v){
        fx->ProcessParam(run::parameterIndex(id),v,fl::UpdateValue);
    };
    float spt=0;
    for(int i=0;i<8192;++i){
        if(i==0||i==2813||i==5027){
            float bpm=i==0?137.5f:i==2813?75.f:181.f;
            spt=float(60.*sr/(bpm*ppq));
            fx->ProcessEvent(0,bits(bpm),0);fx->Dispatcher(fl::SetSamplesPerTick,0,bits(spt));
        }
        if(i==723||i==950)change(Hold,i==723?65536:0);
        if(i==1100||i==1203)change(Bypass,i==1100?65536:0);
        if(i==1310||i==1350)fx->Dispatcher(fl::SetEnabled,0,i==1350);
        if(i==2520||i==2681)fx->Dispatcher(fl::SetPlaying,0,i==2681);
        if(i==4001)change(Seed,(k*5941u+65)&65535);
        if(i==5213)change(Depth,59632);
        if(i==6144)change(Phase,24576);
        if(i==7117)change(Smooth,33423);
        const int tick=k%2?(i%(ppq*4)):i+(i>=2000?ppq*132:0);
        if((k%2&&tick==0)||(!(k%2)&&i==2000))fx->Dispatcher(fl::Seek,0,0);
        h.position=std::floor(double(tick)*spt)/(double(spt)*ppq);
        h.output=UINT32_MAX;fx->NewTick();
        assert(std::fwrite(&h.output,sizeof h.output,1,out)==1);
    }
    fx->DestroyObject();assert(h.events>0);return h.events;
}
}
int main(int argc,char** argv){
    if(argc!=3){std::fprintf(stderr,"Usage: Parity <plugin> <output.bin>\n");return 2;}
#ifdef __APPLE__
    auto lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
    if(!lib){std::fprintf(stderr,"%s\n",dlerror());return 1;}
    auto make=reinterpret_cast<Factory>(dlsym(lib,"CreatePlugInstance"));
#else
    auto lib=LoadLibraryA(argv[1]);assert(lib);
    const auto fn=GetProcAddress(lib,"CreatePlugInstance");
    Factory make=nullptr;static_assert(sizeof(fn)==sizeof(make));
    std::memcpy(&make,&fn,sizeof make);
#endif
    assert(make);
    auto* f=std::fopen(argv[2],"wb");assert(f);
    unsigned total=0;
    for(int k=0;k<128;++k)total+=runCase(make,k,f);
    assert(std::fclose(f)==0);
    std::printf("Parity  128 cases, 1048576 ticks, %u controller events\n",total);
#ifdef __APPLE__
    assert(dlclose(lib)==0);
#else
    assert(FreeLibrary(lib));
#endif
}
