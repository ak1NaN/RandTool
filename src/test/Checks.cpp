// Offline checks for the actual DLL. No FL installation, audio device,
// controller, visible windows, input injection or desktop capture required.
#define RAND_TEST 1
#include "../core/windows/WinEditor.cpp"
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
    double beat=0;
    Word Dispatcher(Word tag,Word code,Word index,Word data)override{
        if(code==fl::MixingTime){
            assert(index==0&&data);
            auto& time=*reinterpret_cast<fl::Time*>(data);
            time.t=beat;time.t2=0; ++queries;
        }else if(code==fl::Resized)++resizes;
        else if(code==fl::SetDirty)++dirty;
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
IStream* memory(){
    IStream* stream=nullptr;
    assert(SUCCEEDED(CreateStreamOnHGlobal(nullptr,TRUE,&stream)));
    return stream;
}
void rewindState(IStream* s){
    LARGE_INTEGER o{};assert(SUCCEEDED(s->Seek(o,STREAM_SEEK_SET,nullptr)));
}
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
    auto initial=read(p);
    assert(!initial.run);initial.run=1;apply(p,initial);
}
void identity(Factory make){
    Host host{};
    assert(!make(nullptr,0));
    std::vector<Handle> all;
    std::set<std::string> labels;
    std::set<int> seeds;
    for(int i=0;i<64;i++){
        all.emplace_back(make(&host,1000+i));
        auto* f=all.back().get();
        assert(f&&f->editor==nullptr&&f->tag==1000+i&&f->info);
        assert(f->info->version==1&&f->info->controllers==1&&f->info->params==sml::exposedCount);
        assert((f->info->flags&(fl::NoProcess|fl::WantTick))==(fl::NoProcess|fl::WantTick));
        assert(std::string(f->info->name)=="RAND Tool");
        assert(labels.insert(name(f,7,0)).second);
        for(int out=1;out<9;++out)assert(name(f,7,out).empty());
        assert(seeds.insert(get(f,sml::Seed)).second);
        start(f);f->NewTick();
        assert(host.lastTag==f->tag&&host.count==i+1);
    }
    all[1].reset();
    Handle replacement(make(&host,123));assert(name(replacement.get(),7,0)=="ID 02");
    assert(name(all[0].get(),7,0)=="ID 01");
    assert(name(all[2].get(),7,0)=="ID 03");
    assert(get(all[0].get(),sml::Seed)==13);
    assert(set(all[0].get(),sml::Depth,12345)==12345);
    assert(get(all[2].get(),sml::Depth)==65536);
    assert(host.queries==0&&host.edits==0&&host.dirty==0);
    std::puts("PASS  DLL export, 64 controllers with distinct seeds, slot reuse and isolation");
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
    std::puts("PASS  18 parameters and labels, conversion vs. update, audio pass-through and no MIDI interception");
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
#include "Benchmark.hpp"
#include "Sync.hpp"
#include "Portable.hpp"
void backward(Factory make){
    Host old{},other{};
    Handle a(make(&old,1)),b(make(&other,2));
    auto* f=a.get();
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
void panel(){
    using namespace sml;
    using namespace sml::win;
    Host host{};
    Editor p(&host,20),q(&host,40);
    Panel ui(&p);
    assert(ui.surface&&ui.session.token);
    assert(hit(buttons,67,58)==MapButton&&hit(buttons,150,56)==RunButton);
    assert(hit(buttons,151,14)==-1&&hit(buttons,448,319)==Retrigger);
    for(int i=0;i<buttonCount;++i){
        auto r=buttons[i];assert(hit(buttons,r.x+r.w/2,r.y+r.h/2)==i);
    }
    for(int i=0;i<display::dialCount;++i){
        auto r=display::dials[i];assert(hit(display::dials,r.x+r.w/2,r.y+r.h/2)==i);
    }
    assert(!p.requested&&p.lane==0&&q.lane==1);
    auto caption=ui.status(Config(p.knobs.snapshot()));
    assert(caption==L"1.00 Hz");
    p.knobs.set(Sync,1.);p.knobs.set(Division,0.);p.lastBpm=137.5;
    assert(ui.status(Config(p.knobs.snapshot()))==L"137.5 BPM  ·  1/64");
    p.knobs.set(Sync,0.);p.knobs.set(Division,specs[Division].start);p.lastBpm=120;
    Gdiplus::Bitmap b(2*width,2*height,PixelFormat32bppPARGB);
    assert(b.GetLastStatus()==Gdiplus::Ok);
    {
        Canvas painter(&b,ui.fonts.get());
        painter.full(p,p.knobs.snapshot(),Config(p.knobs.snapshot()),caption,false,false);
    }
    CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    assert(b.Save(L"RAND Tool.png",&png)==Gdiplus::Ok);
    auto checkpoint=read(&p);
    auto press=[&](bool right){
        ui.down(67,58,false,right);ui.up(67,58,right);
    };
    press(true);assert(ui.pendingClear);
    {Canvas paint(&b,ui.fonts.get());paint.mapState(ui.pendingClear);}
    assert(b.Save(L"RAND Tool Confirm.png",&png)==Gdiplus::Ok);
    press(true);assert(!ui.pendingClear&&!host.kills);
    {Canvas paint(&b,ui.fonts.get());paint.mapState(ui.pendingClear);}
    assert(b.Save(L"RAND Tool Canceled.png",&png)==Gdiplus::Ok);
    for(int k=0;k<40;++k){
        press(false);assert(!ui.pendingClear&&host.kills==0);
        press(true);assert(ui.pendingClear&&!p.requested);
        press(true);assert(!ui.pendingClear&&!p.requested);
    }
    // Static header and its previous arrow cannot interact with routing.
    for(int px:{123,151,185,194})for(bool right:{false,true}){
        ui.down(px,15,false,right);ui.up(px,15,right);
        assert(!ui.pendingClear&&ui.button==-1&&ui.drag==-1);
    }
    press(true);ui.down(67,58,false);ui.up(112,88,false);assert(!ui.pendingClear);
    press(true);ui.down(67,58,false);ui.up(67,58,true);assert(!ui.pendingClear);
    press(true);ui.down(233,12,false);ui.up(233,12,false);assert(!ui.pendingClear);
    press(true);apply(&p,checkpoint);press(false);assert(!ui.pendingClear&&!host.kills);
    ui.down(67,58,false,true);apply(&p,checkpoint);ui.up(67,58,true);
    assert(!ui.pendingClear&&!host.kills);
    auto again=read(&p);
    assert(!std::memcmp(&checkpoint,&again,sizeof again)&&!host.count&&!host.queries&&!host.dirty&&!host.edits&&!host.kills);
    ui.clicked(RunButton);p.NewTick();assert(p.requested&&host.count==1&&p.displayValue==host.last);
    ui.clicked(RunButton);p.NewTick();assert(!p.requested&&host.count==1&&host.dirty==2);
    ui.clicked(RunButton);p.NewTick();assert(host.count==2&&host.dirty==3);
    ui.clicked(HoldButton);int v=host.last;
    for(int j=0;j<400;++j)p.NewTick();
    assert(host.count==2&&host.last==v);
    p.publish=true;p.NewTick();assert(host.count==3&&host.last==v);
    ui.clicked(HoldButton);ui.clicked(Retrigger);p.NewTick();assert(host.count==4);
    ui.clicked(PowerButton);assert(get(&p,Bypass)==65536);ui.clicked(PowerButton);
    ui.clicked(SyncButton);ui.clicked(HzButton);
    assert(host.edits==6);
    ui.clicked(FastButton);assert(p.knobs.get(Boost)==1);ui.clicked(FastButton);
    auto seed=p.knobs.get(Seed);ui.clicked(Reseed);assert(seed!=p.knobs.get(Seed));
    p.edit(Seed,2701./65535.);
    p.edit(Rate,rateN(2.4));p.edit(Smooth,.18);
    p.edit(Depth,.87);p.edit(Minimum,.08);p.edit(Maximum,.93);
    for(int j=0;j<1300;j++)p.NewTick();
    {Canvas paint(&b,ui.fonts.get());paint.full(p,p.knobs.snapshot(),Config(p.knobs.snapshot()),ui.status(Config(p.knobs.snapshot())),false,false);}
    auto saved=read(&p);
    int sent=host.count,edits=host.edits,dirty=host.dirty;
    press(true);assert(ui.pendingClear&&p.requested&&host.routes==1);
    {Canvas paint(&b,ui.fonts.get());paint.full(p,p.knobs.snapshot(),Config(p.knobs.snapshot()),ui.status(Config(p.knobs.snapshot())),false,ui.pendingClear);}
    assert(b.Save(L"RAND Tool Clear.png",&png)==Gdiplus::Ok);
    press(true);assert(!ui.pendingClear&&p.requested&&host.kills==0);
    press(false);assert(!ui.pendingClear&&!host.kills);
    press(true);press(false);
    auto persisted=read(&p);
    assert(host.kills==1&&host.killedLast==0&&host.killedTag==p.tag);
    assert(!ui.pendingClear&&p.requested&&!std::memcmp(&saved,&persisted,sizeof saved));
    assert(host.count==sent&&host.edits==edits&&host.dirty==dirty+1&&host.changes==0);
    assert(q.lane==1&&!q.requested&&q.info->controllers==1&&host.first==0&&host.second==255);
    assert(host.hint.find("ID 01")!=std::string::npos);
    press(false);assert(host.kills==1);
    for(int j=0;j<600;j++)p.NewTick();
    assert(host.count>sent&&host.routes==1);
    // A new link can immediately reuse the same ID. Exercise the second
    // instance while stopped, then a legacy multi-output state.
    Panel second(&q);host.first=255;
    second.clicked(MapButton,true);second.clicked(MapButton,false);
    assert(!q.requested&&host.kills==2&&host.killedTag==40&&host.killedLast==0);
    assert(host.first==255&&host.second==0&&host.changes==0);
    auto original=read(&q);
    auto old=multi(&p);loadExtended(&p,old);
    press(true);press(true);
    assert(!ui.pendingClear&&host.kills==2&&p.info->controllers==8);
    auto kept=saveFull(&p);assert(!std::memcmp(&kept,&old,sizeof old));
    host.second=255;
    press(true);press(false);
    assert(host.kills==3&&host.killedLast==7&&host.killedTag==20&&host.changes==1);
    assert(host.first==0&&host.second==255&&q.info->controllers==1&&p.info->controllers==1);
    assert(name(&p,7,0)=="ID 01"&&name(&p,7,1).empty()&&p.requested);
    auto compressed=read(&p);assert(compressed.outputs==1&&compressed.version==4);
    assert(!std::memcmp(&compressed,&saved,sizeof saved));
    host.routes=0;p.NewTick();assert(host.routes==1);
    auto other=read(&q);assert(!std::memcmp(&other,&original,sizeof original));
    std::puts("PASS  plain ID, right/left confirm, right/right cancel, release outside, stale input, wrong button");
    std::puts("PASS  clear only the chosen instance, preserve settings, keep Run/Stop, retire legacy outputs on confirmation");
    std::puts("PASS  original dial and button positions, rate, hold, clocks, trigger and power");
}
#include "WindowsViews.hpp"
}
int main(){
    _set_error_mode(_OUT_TO_STDERR);
    wchar_t path[MAX_PATH]{};
    DWORD n=GetFullPathNameW(L"RAND Tool_x64.dll",MAX_PATH,path,nullptr);
    assert(n>0&&n<MAX_PATH);
    HMODULE lib=LoadLibraryExW(path,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    assert(lib);
    FARPROC proc=GetProcAddress(lib,"CreatePlugInstance");
    Factory make=nullptr;
    static_assert(sizeof(proc)==sizeof(make));
    std::memcpy(&make,&proc,sizeof proc);assert(make);
    identity(make);automation(make);roundtrip(make);clocks(make);precision(make);bench(make);
    backward(make);compatibility(make);panel();portableChecks();windowsViews();windowLifetime(make);assert(FreeLibrary(lib));
}
