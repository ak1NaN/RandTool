#pragma once
// The two test drivers share all controller logic, state and timing checks.
#define RAND_TEST 1
#include "../Engine.hpp"
#ifdef _WIN32
#include <objbase.h>
#else
#include "macOS/MemoryStream.hpp"
#include <dlfcn.h>
#endif
#include <cassert>
#include <chrono>
#include <set>
#include <vector>
#include <string>
#include <memory>
#ifdef NDEBUG
#error These tests require assertions.
#endif

namespace {
using fl::Word;
using Fx=fl::Effect;
using Factory=Fx* (*)(fl::Host*,Word);
struct Destroy {void operator()(Fx* p) const {if(p)p->DestroyObject();}};
using Handle=std::unique_ptr<Fx,Destroy>;
struct Host : fl::Host {
    int count=0,queries=0,edits=0,dirty=0,hints=0;
    unsigned routes=0,first=255,second=255;
    int kills=0,changes=0,resizes=0;
    Word killedTag=-1,killedLast=-1;
    std::string hint;
    int last=-1;
    Word lastTag=0;
    double beat=0,millis=0;
    int localQueries=0,msQueries=0;
    Word Dispatcher(Word tag,Word code,Word index,Word data)override{
        if(code==fl::MixingTime){
            assert((index==0||index==fl::SongBeats||index==fl::SongMilliseconds)&&data);
            auto& time=*reinterpret_cast<fl::Time*>(data);
            time.t=index==fl::SongMilliseconds?millis:beat;time.t2=0; ++queries;
            if(index==fl::SongBeats)++localQueries;
            if(index==fl::SongMilliseconds)++msQueries;
        }else if(code==fl::Resized)++resizes;else if(code==fl::SetDirty)++dirty;
        else if(code==fl::KillIntCtrl){
            assert(index==0&&(data==0||data==7)&&(tag==20||tag==40));
            killedTag=tag;killedLast=data;++kills;
            // In this fixture either one source drives 8 knobs, or 8
            // sources drive one apiece. The requested range covers them.
            (tag==20?first:second)=0;
        }else if(code==fl::NamesChanged){
            assert(index==0&&data==7);++changes;
        }else assert(false&&"Unexpected host callback");
        return 0;
    }
    void OnParamChanged(Word,int i,int value)override{
        assert(i>=0&&i<sml::exposedCount&&value>=0&&value<=65536);++edits;
    }
    void OnHint(Word,const char* msg)override{++hints;hint=msg;}
    void OnControllerChanged(Word tag,Word controller,Word value)override{
        assert(controller>=0&&controller<8&&value>=0&&value<=65536);routes|=1u<<controller;
        last=int(value);lastTag=tag;++count;
    }
};
int bits(float f){int v;std::memcpy(&v,&f,sizeof f);return v;}
int get(Fx* fx,sml::Id id){return fx->ProcessParam(run::parameterIndex(id),0,fl::GetValue);}
int set(Fx* fx,sml::Id id,int v){return fx->ProcessParam(run::parameterIndex(id),v,fl::UpdateValue|fl::GetValue);}
std::string name(Fx* p,int section,int index,int value=0){
    char dest[256]{};p->GetName(section,index,value,dest);return dest;
}
#ifdef _WIN32
IStream* memory(){
    IStream* s=nullptr;
    assert(CreateStreamOnHGlobal(nullptr,TRUE,&s)==S_OK&&s);
    return s;
}
void rewindState(IStream* s){
    LARGE_INTEGER zero{};
    assert(s->Seek(zero,STREAM_SEEK_SET,nullptr)==S_OK);
}
#else
IStream* memory(){return new IStream;}
void rewindState(IStream* s){s->rewind();}
#endif
run::Saved read(Fx* fx){
    IStream* s=memory();fx->SaveRestoreState(s,TRUE);rewindState(s);
    run::Saved data;ULONG n=0;
    assert(s->Read(&data,sizeof data,&n)==S_OK&&n==sizeof data);
    assert(data.magic==0x31544e52&&data.version==4);
    s->Release();return data;
}
void apply(Fx* fx,const run::Saved& data,ULONG size=sizeof(run::Saved)){
    IStream* stream=memory();ULONG n=0;
    assert(stream->Write(&data,size,&n)==S_OK&&n==size);rewindState(stream);
    fx->SaveRestoreState(stream,FALSE);stream->Release();
}
void start(Fx* p){
    // These fixtures use the 76-byte, Random-only version-4 record.
    set(p,sml::Waveform,0);
    auto initial=read(p);
    assert(!initial.run);initial.run=1;apply(p,initial);
}
void identity(Factory make){
    Host host{};
    assert(!make(nullptr,0));
    std::vector<Handle> all;
    std::set<std::string> labels;
    for(int i=0;i<64;i++){
        all.emplace_back(make(&host,1000+i));
        auto* f=all.back().get();
        assert(f&&f->editor==nullptr&&f->tag==1000+i&&f->info);
        assert(f->info->version==1&&f->info->controllers==1&&f->info->params==sml::exposedCount);
        assert((f->info->flags&(fl::NoProcess|fl::WantTick))==(fl::NoProcess|fl::WantTick));
        assert(std::string(f->info->name)=="RE RAND Tool");
        assert(labels.insert(name(f,7,0)).second);
        for(int out=1;out<9;++out)assert(name(f,7,out).empty());
        assert(get(f,sml::Waveform)==8192&&get(f,sml::Seed)==67);
        assert(name(f,1,run::parameterIndex(sml::Waveform),8192)=="Sine");
        for(auto w:{sml::Wave::Random,sml::Wave::Bin,sml::Wave::Stray,sml::Wave::Glider}){
            set(f,sml::Waveform,int(w)*8192);
            assert(get(f,sml::Seed)==67);
        }
        start(f);f->NewTick();
        assert(host.lastTag==f->tag&&host.count==i+1);
    }
    all[1].reset();
    Handle replacement(make(&host,123));assert(name(replacement.get(),7,0)=="ID 02");
    assert(name(all[0].get(),7,0)=="ID 01");
    assert(name(all[2].get(),7,0)=="ID 03");
    assert(get(replacement.get(),sml::Waveform)==8192&&get(replacement.get(),sml::Seed)==67);
    set(all[0].get(),sml::Seed,819);
    set(all[0].get(),sml::Waveform,int(sml::Wave::Glider)*8192);
    assert(get(all[0].get(),sml::Seed)==819&&get(all[2].get(),sml::Seed)==67);
    assert(set(all[0].get(),sml::Depth,12345)==12345);
    assert(get(all[2].get(),sml::Depth)==65536);
    assert(host.queries==0&&host.edits==0&&host.dirty==0);
    std::puts("PASS  factory, 64 independent controllers, Sine and Seed 67, slot reuse and isolation");
}
void automation(Factory make){
    Host host{};Handle h(make(&host,42));auto* f=h.get();
    assert(f->ProcessParam(-1,293,3)==0&&f->ProcessParam(sml::exposedCount,1234,3)==0);
    assert(name(f,0,-1).empty()&&name(f,7,8).empty());
    for(int i=0;i<sml::exposedCount;i++){
        auto id=sml::listed[i];
        assert(name(f,0,i)==sml::specs[id].name);
        int old=get(f,id);
        for(int v:{-300,0,1234,32767,32768,50913,65535,65536,100000}){
            int wanted=int(std::lround(65536.*sml::norm(id,v/65536.)));
            int mapped=f->ProcessParam(i,v,fl::FromMIDI);
            assert(mapped==wanted&&get(f,id)==old);
            assert(set(f,id,v)==wanted&&get(f,id)==wanted);
            assert(!name(f,1,i,v).empty());
            old=wanted;
        }
    }
    fl::Frame src[513]{},dst[513]{};
    for(int i=0;i<513;i++){src[i][0]=(i-250)*.01f;src[i][1]=1.f-src[i][0];}
    f->Eff_Render(src,dst,513);assert(!std::memcmp(src,dst,sizeof src));
    f->Eff_Render(dst,dst,513);assert(!std::memcmp(src,dst,sizeof src));
    f->Eff_Render(nullptr,nullptr,0);
    int msg=0x00007fb0;f->MIDIIn(msg);assert(msg==0x00007fb0);
    std::puts("PASS  20 parameters and labels, conversion vs. update, audio pass-through and no MIDI interception");
}
void seedRange(Factory make){
    Host host{};Handle h(make(&host,43));
    auto* f=h.get();
    set(f,sml::Waveform,0);
    for(int value=0;value<=65535;++value){
        int raw=int(std::lround(65536.*sml::fromPlain(sml::Seed,value)));
        assert(set(f,sml::Seed,raw)==raw);
        auto data=read(f);
        assert(data.values[run::parameterIndex(sml::Seed)]==unsigned(raw));
        set(f,sml::Seed,raw?0:65536);
        apply(f,data);
        assert(sml::plain(sml::Seed,get(f,sml::Seed)/65536.)==value);
    }
    assert(!host.edits&&!host.kills);
    std::puts("PASS  all 65,536 seed values survive FL parameter conversion and save/restore");
}
void roundtrip(Factory make){
    Host ha{},hb{};Handle a(make(&ha,7)),b(make(&hb,33));
    start(a.get());int i=0;
    for(auto id:sml::listed)if(i<sml::originalCount)set(a.get(),id,(3401*++i)%65537);
    set(a.get(),sml::Bypass,0);
    auto saved=read(a.get());
    apply(b.get(),saved);
    auto check=read(b.get());
    assert(saved.number!=check.number);saved.number=check.number;
    assert(!std::memcmp(&saved,&check,sizeof saved));
    for(auto id:sml::listed)assert(get(a.get(),id)==get(b.get(),id));
    a->NewTick();b->NewTick();assert(ha.count==1&&ha.last==hb.last);
    auto suspect=saved;suspect.run=0;suspect.values[0]=0;
    for(ULONG n=0;n<sizeof(saved);++n)apply(b.get(),suspect,n);
    auto bad=suspect;bad.version=6;apply(b.get(),bad);
    bad=suspect;bad.outputs=9;apply(b.get(),bad);
    bad=suspect;bad.outputs=0;apply(b.get(),bad);
    bad=suspect;bad.run=2;apply(b.get(),bad);
    bad=suspect;bad.values[13]=65537;apply(b.get(),bad);
    bad=suspect;bad.magic^=0x10000;apply(b.get(),bad);
    b->SaveRestoreState(nullptr,FALSE);b->SaveRestoreState(nullptr,TRUE);
    check=read(b.get());assert(!std::memcmp(&saved,&check,sizeof saved));
    apply(b.get(),suspect);check=read(b.get());assert(!check.run);
    for(int j=0;j<2500;++j)b->NewTick();
    assert(hb.count==1);
    apply(b.get(),saved);b->NewTick();assert(hb.count==2&&ha.last==hb.last);
    std::puts("PASS  saved state, all 76 truncation lengths, invalid fields, Stop and resume");
}
void clocks(Factory make){
    Host h{};Handle a(make(&h,22));auto f=a.get();
    start(f);
    f->Dispatcher(fl::SetSampleRate,0,48000);
    f->Dispatcher(fl::SetSamplesPerTick,0,bits(240.f));
    f->ProcessEvent(0,bits(125.f),240);
    f->NewTick();assert(h.count==1);
    for(int k=0;k<196;++k)f->NewTick();
    assert(h.count==1);
    for(int k=0;k<7;++k)f->NewTick();
    assert(h.count==2&&h.queries==0);
    for(int mode=0;mode<3;++mode){
        if(mode==0)set(f,sml::Hold,65536);
        if(mode==1)set(f,sml::Bypass,65536);
        if(mode==2)f->Dispatcher(fl::SetEnabled,0,0);
        int n=h.count;
        for(int k=0;k<999;++k)f->NewTick();
        assert(n==h.count);
        set(f,sml::Hold,0);set(f,sml::Bypass,0);f->Dispatcher(fl::SetEnabled,0,1);
        for(int k=0;k<210;++k)f->NewTick();
        assert(h.count>n);
    }
    set(f,sml::Minimum,51000);set(f,sml::Maximum,13000);
    set(f,sml::Depth,0);f->NewTick();assert(h.last==32000);
    set(f,sml::Depth,65536);set(f,sml::Rate,65536);set(f,sml::Boost,65536);set(f,sml::Jitter,65536);
    set(f,sml::Smooth,17000);
    for(int j=0;j<40000;j++){f->NewTick();assert(h.last>=13000&&h.last<=51000);}
    set(f,sml::Sync,65536);set(f,sml::Jitter,0);set(f,sml::Smooth,0);
    fl::TimeSig meter{12,4,96};
    f->Dispatcher(fl::SetTimeSig,0,Word(&meter));
    f->Dispatcher(fl::SetPlaying,0,1);h.beat=0;f->NewTick();
    auto n=h.count;h.beat=2.99;f->NewTick();assert(h.count==n);
    h.beat=3.;f->NewTick();assert(h.count==n+1);
    f->Dispatcher(fl::Seek,0,0);h.beat=0.;f->NewTick();assert(h.count==n+2);
    f->Dispatcher(fl::SetPlaying,0,0);f->NewTick();assert(h.queries==4);
    std::puts("PASS  48 kHz tick clock, Hold, bypass, slot enable, inverted range, 3/4 sync, seek and stopped transport");
}
#include "engine/Benchmark.hpp"
#include "Sync.hpp"

void backward(Factory make){
    Host old{},other{};
    Handle a(make(&old,1)),b(make(&other,2));
    auto* f=a.get();
    set(f,sml::Waveform,0);
    auto init=read(f);
    assert(init.outputs==1&&init.version==4);
    auto state=init;state.run=1;
    state.version=1;apply(f,state,68);assert(read(f).run&&read(f).outputs==1);
    state.version=2;apply(f,state,72);assert(read(f).outputs==1);
    auto restore=[&](unsigned mask,int rows,int bytes=2116){
        IStream* stream=memory();ULONG n=0;
        state.version=3;state.outputs=mask;
        assert(stream->Write(&state,sizeof state,&n)==S_OK&&n==sizeof state);
        std::array<unsigned char,2116> blob{};
        for(int k=0;k<rows;++k)assert(stream->Write(blob.data(),bytes,&n)==S_OK&&int(n)==bytes);
        rewindState(stream);f->SaveRestoreState(stream,FALSE);stream->Release();
    };
    restore(0,0);assert(read(f).outputs==1);
    restore(1,1);assert(read(f).outputs==1);
    restore(256,0);assert(read(f).outputs==1);
    auto before=read(f);
    for(auto m:{257u,512u,0xffffffffu})restore(m,0);
    restore(2,1,2115);restore(255,6);
    auto after=read(f);assert(!std::memcmp(&before,&after,sizeof after));
    restore(129,2);
    assert(f->info->controllers==8&&b->info->controllers==1);
    assert(name(f,7,0)=="ID 01"&&name(f,7,7)=="ID 01  Legacy 08");
    assert(name(b.get(),7,0)=="ID 02"&&name(b.get(),7,1).empty());
    f->NewTick();assert(old.routes==255&&old.count==8);
    auto legacy=read(f);assert(legacy.outputs==8&&legacy.version==4);
    restore(255,8);assert(read(f).outputs==8);
    apply(f,init);assert(f->info->controllers==1&&read(f).outputs==1);
    apply(f,legacy);assert(f->info->controllers==8);
    restore(0,0);old.routes=0;f->NewTick();
    assert(old.routes==1&&name(f,7,1).empty());
    std::puts("PASS  one manual output by default, older sessions and per-instance compatibility");
}
struct ExtendedState {
    run::Saved prefix;
    run::V5Tail tail;
};
static_assert(sizeof(ExtendedState)==464);
void loadExtended(Fx* f,const ExtendedState& data,ULONG size=sizeof(ExtendedState)){
    IStream* stream=memory();ULONG n=0;
    assert(stream->Write(&data,size,&n)==S_OK&&n==size);rewindState(stream);
    f->SaveRestoreState(stream,FALSE);stream->Release();
}
ExtendedState saveFull(Fx* f){
    IStream* stream=memory();f->SaveRestoreState(stream,TRUE);rewindState(stream);
    ExtendedState saved;ULONG n=0;
    assert(stream->Read(&saved,sizeof saved,&n)==S_OK&&n==sizeof saved);
    stream->Release();return saved;
}
ExtendedState multi(Fx* f){
    auto initial=read(f);
    ExtendedState test{initial,{}};
    test.prefix.outputs=8;test.prefix.version=5;test.prefix.run=1;
    for(int i=0;i<8;++i)std::snprintf(test.tail.names[i].data(),48,"Knob %d",i+1);
    return test;
}
void compatibility(Factory make){
    Host h{};Handle first(make(&h,20)),second(make(&h,40));
    auto* f=first.get();
    set(f,sml::Waveform,0);
    auto original=read(f);
    auto data=multi(f);
    for(ULONG n=0;n<sizeof data;++n)loadExtended(f,data,n);
    auto bad=data;bad.prefix.outputs=1;loadExtended(f,bad);
    bad=data;bad.tail.protection=2;loadExtended(f,bad);
    bad=data;bad.tail.names[1].fill('x');loadExtended(f,bad);
    bad=data;bad.tail.names[2][2]='\xff';loadExtended(f,bad);
    bad=data;bad.tail.names[3][2]='\t';loadExtended(f,bad);
    bad=data;bad.tail.names[4][8]='!';loadExtended(f,bad);
    bad=data;bad.tail.protection=1;loadExtended(f,bad);
    auto restored=read(f);assert(!std::memcmp(&original,&restored,sizeof restored));
    for(unsigned p:{0u,1u,255u}){
        auto incoming=data;incoming.tail.protection=p;
        for(int i=0;i<8;++i)if(p&(1u<<i))incoming.tail.names[i]={};
        loadExtended(f,incoming);
        assert(f->info->controllers==8&&second->info->controllers==1);
        assert(name(f,7,0)=="ID 01"&&name(f,7,7)=="ID 01  Legacy 08");
        auto after=saveFull(f);assert(!std::memcmp(&incoming,&after,sizeof after));
        h.routes=0;f->NewTick();assert(h.routes==255&&h.lastTag==20);
    }
    apply(f,original);assert(f->info->controllers==1&&name(f,7,1).empty());
    assert(h.kills==0&&h.changes==0&&h.dirty==0);
    std::puts("PASS  1.4 sessions preserve all eight routes and saved names, 464 truncations and bad metadata rejected");
}
#include "engine/WaveChecks.hpp"
#include "engine/RepeatChecks.hpp"
#include "engine/ShapeChecks.hpp"
#include "engine/ContinuousChecks.hpp"
#include "FLReference.hpp"
void verifyControllers(Factory make){
    identity(make);automation(make);seedRange(make);roundtrip(make);clocks(make);precision(make);
    backward(make);compatibility(make);waveFiles(make);formTest(make);
    repeatState(make);repeatPosition(make);repeatControls(make);repeatMath();
    shapeState(make);measuredControls(make);steppedRepeat(make);steppedIntegral();
    continuousDraws(make);continuousResponse();
    compareToFL(make);bench(make);
}
}
