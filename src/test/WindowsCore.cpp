// Run the controller suite without FL Studio. Without a DLL this tests the
// Windows build of the shared engine. With an explicit path it tests a port.
#include "ControllerCases.hpp"
#include "StressCases.hpp"
#include "engine/ScopeChecks.hpp"

namespace {
// First bar in the portable example, including an out-of-order replay.
void firstBar(Factory make){
    using namespace sml;
    Host h{};Handle fx(make(&h,20));auto* f=fx.get();
    start(f);
    int division=0;
    while(division<divCount&&std::strcmp(divisions[division].label,"1/4")!=0)++division;
    assert(division<divCount);
    auto assign=[&](Id id,double n){set(f,id,int(std::lround(65536.*n)));};
    assign(Sync,1.);assign(Division,fromPlain(Division,division));
    assign(Waveform,0.);assign(Seed,fromPlain(Seed,12345));assign(Repeat,1.);
    assign(Phase,0.);assign(Depth,1.);assign(Offset,.5);assign(Smooth,0.);assign(Jitter,0.);
    assign(Minimum,0.);assign(Maximum,1.);
    fl::TimeSig ts{16,4,96};f->Dispatcher(fl::SetTimeSig,0,Word(&ts));
    f->Dispatcher(fl::SetSampleRate,0,48000);f->Dispatcher(fl::SetSamplesPerTick,0,bits(250.f));
    f->ProcessEvent(0,bits(120.f),0);f->Dispatcher(fl::SetPlaying,0,1);
    const auto saved=dump(f);
    const int expected[]={20374,38937,34219,36214};
    auto step=[&](int k){
        h.beat=k/96.;h.millis=500.*h.beat;f->NewTick();
        assert(h.last==expected[k/96]);
    };
    for(int tick=0;tick<384;++tick)step(tick);
    loadRecord(f,saved);
    for(int beat:{2,0,1,3,0}){f->Dispatcher(fl::Seek,0,0);step(beat*96);}
    std::puts("PASS  Seed 12345 / Repeat / Sync 1/4 / 120 BPM: 20374 38937 34219 36214, restore + seek");
}
fl::Effect* createCore(fl::Host* host,fl::Word tag){
    return host ? new run::Processor(host,tag) : nullptr;
}
}

int wmain(int argc,wchar_t** argv){
    if(argc>2){
        std::fputs("Usage: WindowsCore.exe [path to your compiled 1.8.1 DLL]\n",stderr);
        return 2;
    }
    HRESULT initialized=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(FAILED(initialized)){std::fputs("Cannot start COM\n",stderr);return 1;}
    HMODULE library=nullptr;
    Factory factory=&createCore;
    if(argc==2){
        wchar_t path[32768]{};
        DWORD n=GetFullPathNameW(argv[1],32768,path,nullptr);
        if(n&&n<32768)
            library=LoadLibraryExW(path,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        FARPROC entry=library?GetProcAddress(library,"CreatePlugInstance"):nullptr;
        if(!entry){
            std::fprintf(stderr,"Cannot open the supplied FL effect or its CreatePlugInstance export (%lu)\n",GetLastError());
            if(library)FreeLibrary(library);
            CoUninitialize();
            return 1;
        }
        static_assert(sizeof(factory)==sizeof(entry));
        std::memcpy(&factory,&entry,sizeof(factory));
        std::puts("Checking the supplied native DLL in a test host.");
    }else{
        std::puts("Checking the 1.8.1 shared engine only. No DLL or FL Studio is loaded.");
    }
    verifyControllers(factory);firstBar(factory);
    if(library){
        history();fixedWindowChecks();slowdownHistory();changingHistory();many(factory);manyRepeat(factory);competing(factory);
        assert(FreeLibrary(library));
    }
    CoUninitialize();
    std::puts("All controller tests passed.");
    return 0;
}
