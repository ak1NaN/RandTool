// Compare actual exported controllers, not inline mathematical functions.
// Use -I with the relevant native source directory on each platform.
#include "test/ControllerCases.hpp"

namespace {
void runMatrix(Factory factory,FILE* destination){
    using namespace sml;
    const int rates[]={44100,48000,96000};
    const int ppqs[]={48,96,192,384,960};
    std::array<int32_t,4096> codes{};
    unsigned long long total=0;
    for(int w=0;w<int(waveCount);++w){
        for(int i=0;i<96;++i){
            Host receiver{};
            Handle owner(factory(&receiver,20));assert(owner);
            auto* f=owner.get();start(f);
            auto assign=[&](Id id,double value){set(f,id,int(std::lround(std::clamp(value,0.,1.)*65536.)));};
            assign(Waveform,fromPlain(Waveform,w));assign(Sync,i<72);
            assign(Division,fromPlain(Division,i%24));assign(Seed,fromPlain(Seed,(i*7919u+13u)&65535u));
            assign(Rate,rateN(i==95?40.:i==94?0.:.05+(i*713%1999)*.01));
            assign(Boost,i%2);assign(Repeat,(i/2)%2);
            assign(Minimum,i%6?0.:.885);assign(Maximum,i%6?1.:.1);
            assign(Phase,fromPlain(Phase,(i*37)%101));assign(Depth,i%3?.8:1.);
            assign(Offset,i%8?.5:.275);assign(Jitter,i%4?((i*71)%101)*.01:0.);
            assign(Smooth,i%3?((i*23)%101)*.01:0.);
            assign(WaveShape,i%6?((i*53)%101)*.01:.5);assign(Steps,fromPlain(Steps,i%25));
            assign(PulseWidth,.15+(i%7)*.1);assign(Skew,(i%9)*.125);
            const int ppq=ppqs[i%5],sr=rates[i%3];
            fl::TimeSig ts{i%4==0?12:16,4,ppq};
            f->Dispatcher(fl::SetTimeSig,0,Word(&ts));f->Dispatcher(fl::SetSampleRate,0,sr);
            f->Dispatcher(fl::SetPlaying,0,1);
            float tempo=0;double spt=0;
            for(unsigned n=0;n<codes.size();++n){
                if(n==0||n==1440||n==2839){
                    tempo=n==0?float(60+i*2):n==1440?137.5f:300.f;
                    spt=float(60.*sr/(tempo*ppq));f->ProcessEvent(0,bits(tempo),0);
                    f->Dispatcher(fl::SetSamplesPerTick,0,bits(float(spt)));
                }
                if(n==520||n==580)assign(Hold,n==520);
                if(n==637||n==811)assign(Bypass,n==637);
                if(n==1038||n==1199)f->Dispatcher(fl::SetEnabled,0,n==1199);
                if(n==1501)assign(Jitter,.96);
                if(n==2048||n==3150)f->Dispatcher(fl::Seek,0,0);
                if(n==2601)assign(WaveShape,.625);
                if(n==3114)assign(Steps,fromPlain(Steps,17));
                if(n==3550)assign(Rate,rateN(.1));
                const unsigned tick=n<2048?n:n<3150?n-2048+330*ppq:n-3150;
                receiver.beat=std::floor(tick*spt)/(double(ppq)*spt);
                receiver.millis=receiver.beat*60000./tempo;
                const int prior=receiver.count;f->NewTick();
                codes[n]=receiver.count==prior?-1:receiver.last;
            }
            assert(std::fwrite(codes.data(),sizeof(int32_t),codes.size(),destination)==codes.size());
            total+=codes.size();
        }
    }
    std::printf("PASS  9 waveforms, 864 scenarios, %llu tick records with suppressed writes marked -1\n",total);
}
}
int main(int argc,char** argv){
    assert(argc==3);
#ifdef __APPLE__
    auto lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);if(!lib)std::puts(dlerror());assert(lib);
    auto factory=reinterpret_cast<Factory>(dlsym(lib,"CreatePlugInstance"));
#else
    HMODULE lib=LoadLibraryA(argv[1]);assert(lib);
    auto entry=GetProcAddress(lib,"CreatePlugInstance");Factory factory=nullptr;
    static_assert(sizeof factory==sizeof entry);std::memcpy(&factory,&entry,sizeof factory);
#endif
    assert(factory);
    FILE* f=std::fopen(argv[2],"wb");assert(f);
    runMatrix(factory,f);assert(!std::fclose(f));
#ifdef __APPLE__
    assert(!dlclose(lib));
#else
    assert(FreeLibrary(lib));
#endif
}
