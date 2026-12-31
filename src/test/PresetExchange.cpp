// Run both directions from a scratch directory. Build against the
// corresponding platform's native file handlers, with src on the search path.
#include <cassert>
#include <cstdio>
#ifdef __APPLE__
#import <AppKit/AppKit.h>
#include "Engine.hpp"
#include "macOS/Presets.hpp"
#else
#include "windows/Files.hpp"
#endif
using namespace sml;
static Preset example(unsigned wave){
    Parameters p;
    for(unsigned w=0;w<waveCount;++w){
        p.setFor(Jitter,fromPlain(Jitter,(wave*13+w*19)%101),Wave(w));
        p.setFor(Smooth,fromPlain(Smooth,(wave*41+w*51)%101),Wave(w));
    }
    p.set(Waveform,fromPlain(Waveform,wave));
    p.set(Repeat,1);p.set(Seed,fromPlain(Seed,12345+wave));
    p.set(Phase,fromPlain(Phase,19*wave%101));p.set(WaveShape,.125+wave*.0625);
    p.set(Steps,fromPlain(Steps,wave+1));p.set(Depth,.12345);
    p.set(Sync,wave%2);p.set(Division,fromPlain(Division,wave+3));
    p.set(Minimum,.97);p.set(Maximum,.0125);
    auto preset=Preset::capture(p);assert(preset.valid());return preset;
}
int main(int argc,char** argv){
    assert(argc==2&&(!std::strcmp(argv[1],"read")||!std::strcmp(argv[1],"write")));
    const bool writing=!std::strcmp(argv[1],"write");
#ifdef __APPLE__
    @autoreleasepool{
    NSString* dir=NSFileManager.defaultManager.currentDirectoryPath;
#else
    wchar_t dir[32768]{};const DWORD n=GetCurrentDirectoryW(32768,dir);assert(n&&n<32768);
#endif
    for(unsigned i=0;i<waveCount;++i){
        const Preset expected=example(i);Preset p{};
#ifdef __APPLE__
        NSString* leaf=[NSString stringWithFormat:@"Mod 预设 %u.rertpreset",i];
        NSURL* path=[NSURL fileURLWithPath:[dir stringByAppendingPathComponent:leaf]];
        if(writing)assert(mac::savePreset(path,expected));
        assert(mac::readPreset(path,p));
#else
        const auto path=win::join(dir,win::format(L"Mod 预设 %u.rertpreset",i));
        if(writing)assert(win::savePreset(path,expected));
        assert(win::readPreset(path,p));
#endif
        assert(expected.encode()==p.encode());
        Parameters loaded;p.apply(loaded);assert(Preset::capture(loaded).encode()==expected.encode());
    }
#ifdef __APPLE__
    }
#endif
    std::printf("PASS  %s nine 300-byte presets including Unicode paths and all texture banks\n",writing?"Wrote and read":"Read");
}
