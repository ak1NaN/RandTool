// Optional read-only comparison with a previous Windows 1.7 or 1.8 DLL.
// The old binary is supplied by the tester and is never part of a release.
#include "ControllerCases.hpp"
#include <cstdio>
struct Native {
    HMODULE library=nullptr;
    Factory create=nullptr;
    explicit Native(const wchar_t* file){
        wchar_t path[32768]{};DWORD count=GetFullPathNameW(file,32768,path,nullptr);assert(count&&count<32768);
        library=LoadLibraryExW(path,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);assert(library);
        FARPROC fn=GetProcAddress(library,"CreatePlugInstance");assert(fn);
        static_assert(sizeof fn==sizeof create);std::memcpy(&create,&fn,sizeof fn);
    }
    ~Native(){assert(FreeLibrary(library));}
};
int wmain(int argc,wchar_t** argv){
    _set_error_mode(_OUT_TO_STDERR);
    assert(argc==3);
    assert(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)));
    using namespace sml;
    Native old(argv[1]),current(argv[2]);
    std::array<unsigned,waveCount> differences{};
    for(unsigned i=0;i<216;i++){
        Host a{},b{};
        Handle x(old.create(&a,20)),y(current.create(&b,40));
        assert(x&&y&&y->info->params==20);
        const bool extended=x->info->params==20;
        assert((extended||x->info->params==18)&&!std::strcmp(x->info->name,extended?"RE RAND Tool":"RAND Tool"));
        assert(!std::strcmp(y->info->name,"RE RAND Tool"));
        assert(get(y.get(),Waveform)==8192&&get(y.get(),Seed)==67);
        const auto original=dump(x.get());
        loadRecord(y.get(),original);
        assert(get(x.get(),Waveform)==get(y.get(),Waveform)&&get(x.get(),Seed)==get(y.get(),Seed));
        assert(original==dump(y.get()));
        assert(x->info->flags==y->info->flags&&x->info->controllers==1&&y->info->controllers==1);
        start(x.get());
        for(unsigned w=0;w<waveCount;w++){
            set(x.get(),Waveform,int(w)*8192);set(x.get(),Jitter,int((w*7142+i*1409)%65537));
            set(x.get(),Smooth,int((w*4369+i*127)%65537));
        }
        for(Id id:{Seed,Minimum,Maximum,Rate,Offset,Depth,Phase,Skew,PulseWidth})
            set(x.get(),id,int(((i+119)*449u*(unsigned(id)+1))%65537));
        set(x.get(),Repeat,((i/9)%2)*65536);set(x.get(),Sync,((i/18)%2)*65536);
        set(x.get(),Division,int((i/9)*65536/23));
        if(extended){
            set(x.get(),WaveShape,int((i*3199)%65537));
            set(x.get(),Steps,int(std::lround((i%25)*65536./24.)));
        }
        const unsigned wave=i%waveCount;set(x.get(),Waveform,wave*8192);
        auto bytes=dump(x.get());loadRecord(y.get(),bytes);
        assert(name(x.get(),7,0)==name(y.get(),7,0));
        for(int j=0;j<x->info->params;j++)assert(get(x.get(),listed[j])==get(y.get(),listed[j]));
        if(!extended)assert(get(y.get(),Steps)==0&&get(y.get(),WaveShape)==32768);
        assert(dump(y.get())==bytes);
        for(auto* p:{x.get(),y.get()}){
            fl::TimeSig ts{16,4,96};
            p->Dispatcher(fl::SetTimeSig,0,Word(&ts));p->Dispatcher(fl::SetSampleRate,0,48000);
            p->Dispatcher(fl::SetSamplesPerTick,0,bits(250.f));p->ProcessEvent(0,bits(120.f),0);
            p->Dispatcher(fl::SetPlaying,0,1);
        }
        for(int j=0;j<1536;++j){
            a.beat=b.beat=j/96.;a.millis=b.millis=500.*a.beat;
            x->NewTick();y->NewTick();
            if(a.last!=b.last)++differences[wave];
        }
        assert(a.lastTag==20&&b.lastTag==40);
    }
    std::puts("PASS  216 previous state streams across nine waves, byte-identical load/save in 1.8.1");
    for(unsigned w=0;w<waveCount;w++)std::printf("Reference  %-8s %u different held levels of 36864\n",waves[w],differences[w]);
    for(auto n:differences)assert(n==0);
    CoUninitialize();
}
