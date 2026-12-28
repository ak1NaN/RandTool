#pragma once
#include "FL.hpp"
#include <array>
#include <atomic>
#include <algorithm>
#include <cstddef>
#include "SyncClock.hpp"
#include "core/Scope.hpp"
#include "core/Repeat.hpp"
#include <cstdio>
#include <new>
#include <mutex>
namespace run {
using fl::Word;
inline constexpr fl::Info meta{1,"RAND Tool","RAND Tool",fl::NewVoice|fl::WantTick|fl::NoProcess|fl::NoSleep|fl::platformFlags,
                     sml::exposedCount,0,1,0,{}};
inline int parameterIndex(sml::Id p){
    for(int i=0;i<sml::exposedCount;i++)if(sml::listed[i]==p)return i;
    return -1;
}
inline double asFloat(Word bits){
    float f;std::memcpy(&f,&bits,sizeof(f));return f;
}
// Host ownership always comes from (instance tag, output index). Numbering
// only identifies the controller in the panel and FL's menu. A number
// is never used to address a target, so reusing a number cannot inherit links.
struct Slots {
    static constexpr int max=2048;
    inline static std::atomic<bool> taken[max]{};
    static bool reserve(int n)noexcept{
        return n>=0&&n<max&&!taken[n].exchange(true);
    }
    static int acquire()noexcept{
        for(int i=0;i<max;++i)if(reserve(i))return i;
        return -1;
    }
    static void release(int n)noexcept{if(n>=0&&n<max)taken[n]=false;}
};
struct Saved {
    uint32_t magic=0x31544e52u,version=4,run=0;
    uint32_t values[sml::originalCount]{};
    uint32_t number=UINT32_MAX,outputs=1;
};
static_assert(sizeof(Saved)==76);
// 1.4 wrote eight names. Keep this data only while preserving old routing.
// These captions never describe the number of links, so they are not used
// to decide whether a previously exposed source is safe to retire.
struct V5Tail {
    uint32_t protection=0;
    std::array<std::array<char,48>,8> names{};
    bool valid()const noexcept{
        if(protection!=0&&protection!=1&&protection!=255)return false;
        for(unsigned i=0;i<names.size();++i){
            auto& s=names[i];
            if(s.back()||(s[0]&&(protection&(1u<<i))))return false;
            size_t n=0;
            for(;n<s.size()&&s[n];++n)if(static_cast<unsigned char>(s[n])<32||s[n]==127)return false;
            for(size_t j=n;j<s.size();++j)if(s[j])return false;
            if(n&&!fl::validCaption(s.data(),n))return false;
        }
        return true;
    }
};
static_assert(sizeof(Saved)+sizeof(V5Tail)==464);
// Keep the old wire format whenever possible. Version 6 appends a fixed,
// validated wave block, then the original 1.4 caption block when present.
struct WaveState {
    uint32_t form=0,skew=32768,pulse=32768,legacy=0;
    std::array<std::array<uint32_t,2>,sml::waveCount-1> texture{};
    bool valid(uint32_t outputs)const noexcept{
        if(form>=sml::waveCount||skew>65536||pulse>65536||legacy>1||(legacy&&outputs!=8))return false;
        for(auto& pair:texture)for(auto v:pair)if(v>65536)return false;
        return true;
    }
    bool needed()const noexcept{
        if(form||skew!=32768||pulse!=32768)return true;
        for(auto& pair:texture)if(pair[0]||pair[1])return true;
        return false;
    }
    void capture(const sml::Parameters& p)noexcept{
        using namespace sml;
        form=unsigned(p.active());
        skew=uint32_t(std::lround(p.get(Skew)*65536.));
        pulse=uint32_t(std::lround(p.get(PulseWidth)*65536.));
        for(unsigned k=1;k<waveCount;++k)for(auto id:{Jitter,Smooth})
            texture[k-1][id-Jitter]=uint32_t(std::lround(p.getFor(id,Wave(k))*65536.));
    }
    void load(sml::Parameters& p)const noexcept{
        using namespace sml;
        p.set(Skew,skew/65536.);p.set(PulseWidth,pulse/65536.);
        for(unsigned k=1;k<waveCount;++k)for(auto id:{Jitter,Smooth})
            p.setFor(id,texture[k-1][id-Jitter]/65536.,Wave(k));
        p.set(Waveform,form/double(waveCount-1));
    }
};
static_assert(sizeof(WaveState)==80&&sml::exposedCount==18&&sml::listed[17]==sml::Repeat);
// Version 7 adds an explicit Repeat switch to the v6 wave data. Off saves
// in the exact prior format, including projects with the legacy output bank.
struct RepeatState {uint32_t repeat=0;};
static_assert(sizeof(RepeatState)==4);
enum class RunState { Stopped, Running, Coast };
struct Clock {
    std::atomic<double> seconds{0.};
    double now() const noexcept{return seconds.load(std::memory_order_relaxed);}
};
struct Processor:fl::Effect {
    fl::Host *host;
    std::atomic<int> lane{Slots::acquire()};
    Clock clock;
    sml::Scope scope;
    // The numeric readout and FL share the same high-resolution value.
    // The original scope remains an integer drawing buffer.
    std::atomic<int> displayValue{-1};
    std::atomic<sml::Wave> displayedWave{sml::Wave::Random};
    std::atomic<RunState> status{RunState::Stopped};
    std::atomic<bool> armed{false},evolving{true};
    // FL owns the links. New instances expose one controller. Only an old
    // project with a previously used secondary output can request the wider
    // layout. The descriptor is private to this instance.
    fl::Info descriptor=meta;
    std::atomic<unsigned> outputCount{1};
    std::mutex stateLock;
    bool preserveV5=false;
    V5Tail v5{};
    sml::Parameters knobs;
    sml::Motion motion;
    sml::RepeatMotion repeatMotion;
    bool wasRepeating=false;
    // These two fields are used by the mixing thread only. Build a fresh
    // configuration on every change, avoiding pow and rounding on steady ticks.
    sml::Values priorKnobs{};
    sml::Config tickConfig{priorKnobs};
    std::atomic<double> lastBpm{120},ppq{96},lastBar{4},sampleRate{44100},samplesPerTick{0};
    std::atomic<bool> requested{false},enabled{true},playing{false},jump{false};
    std::atomic<bool> publish{false};
    std::atomic<unsigned> retrigger{0},revision{0};
    unsigned previousRevision=0;
    int previous=-1;
    explicit Processor(fl::Host* h,Word t):host(h){
        info=&descriptor;tag=t;
        const int n=lane.load();
        knobs.set(sml::Seed,sml::initialSeed(n>=0?n:int(uintptr_t(t)&0xffff))/65535.);
    }
    ~Processor()override{Slots::release(lane.load());}
    void renumber(int n)noexcept{
        if(n!=lane.load()&&Slots::reserve(n))Slots::release(lane.exchange(n));
    }
    void restoreOutputs(unsigned count,const V5Tail* tail=nullptr){
        std::lock_guard<std::mutex> hold(stateLock);
        preserveV5=tail!=nullptr;
        v5=tail?*tail:V5Tail{};
        descriptor.controllers=int(count);
        outputCount.store(count,std::memory_order_release);
    }
    Word notify(Word code, Word i=0,Word v=0){return host->Dispatcher(tag,code,i,v);}
    // Called on the UI thread only after an explicit confirmation.
    // The SDK uses an inclusive range within the sending instance.
    // An old multi-output instance becomes a single source after clearing.
    bool clearLinks(){
        const unsigned n=outputCount.load();
        if(!host||(n!=1&&n!=8))return false;
        const auto before=revision.load();
        notify(fl::KillIntCtrl,0,n-1);
        if(before!=revision.load())return false;
        if(n!=1){
            restoreOutputs(1);
            notify(fl::NamesChanged,0,7);
        }
        notify(fl::SetDirty);
        return true;
    }
    virtual void display(fl::Window){}
    void setRun(bool on){
        requested=on;
        if(on)publish=true;else armed=false;
        notify(fl::SetDirty);
    }
    void edit(sml::Id p,double n){
        if(!sml::exposed(p))return;
        int normalized=int(std::lround(sml::norm(p,n)*65536.));
        knobs.set(p,normalized/65536.);
        host->OnParamChanged(tag,parameterIndex(p),normalized);
    }
    Word Dispatcher(Word id,Word i,Word v) override{
        switch(id){
            case fl::ShowEditor: display(reinterpret_cast<fl::Window>(v));break;
            case fl::SetEnabled: enabled=(v!=0);break;
            case fl::SetPlaying: playing=(v!=0);break;
            case fl::Seek: jump=true;break;
            case fl::SetSampleRate: if(v>=8000&&v<=768000)sampleRate=double(v);break;
            case fl::SetSamplesPerTick:{
                auto x=asFloat(v);if(x>0&&x<1000000)samplesPerTick=x;break;
            }
            case fl::SetTimeSig:if(v){
                auto& s=*reinterpret_cast<const fl::TimeSig*>(v);
                if(s.ppq>=1&&s.ppq<=32768)ppq=double(s.ppq);
                if(s.stepsPerBeat>0&&s.stepsPerBar>0)
                    lastBar=std::clamp(double(s.stepsPerBar)/s.stepsPerBeat,.125,64.);
                break;
            }break;
            case fl::GetParamInfo: if(i>=0&&i<sml::exposedCount){
                auto p=sml::listed[i];
                return (p==sml::Offset||p==sml::Skew)?4:
                  ((sml::specs[p].n==1||p==sml::Division||p==sml::Seed||p==sml::Waveform)?1:0);
            }break;
        }
        return 0;
    }
    void SaveRestoreState(fl::Stream* stream,fl::Switch save)override{
        if(!stream)return;
        Saved state;V5Tail old{};WaveState waves{};RepeatState extra{};fl::ByteCount n=0;
        if(save){
            state.run=requested?1u:0u;
            state.number=uint32_t(lane.load());
            for(int i=0;i<sml::originalCount;i++)
                state.values[i]=uint32_t(std::lround(knobs.getFor(sml::listed[i],sml::Wave::Random)*65536.));
            waves.capture(knobs);
            extra.repeat=knobs.get(sml::Repeat)>.5;
            {
                std::lock_guard<std::mutex> hold(stateLock);
                state.outputs=outputCount.load();
                if(preserveV5){state.version=5;old=v5;waves.legacy=1;}
            }
            if(waves.needed())state.version=6;
            if(extra.repeat)state.version=7;
            if(fl::failed(stream->Write(&state,sizeof state,&n))||n!=sizeof state)return;
            if(state.version>=6&&(fl::failed(stream->Write(&waves,sizeof waves,&n))||n!=sizeof waves))return;
            if(state.version==7&&(fl::failed(stream->Write(&extra,sizeof extra,&n))||n!=sizeof extra))return;
            if(waves.legacy)stream->Write(&old,sizeof old,&n);
            return;
        }
        // A four-byte flag is the local prototype state. No old VST3 preset
        // is imported or rewritten here; that component remains independent.
        if(fl::failed(stream->Read(&state.magic,4,&n))||n!=4)return;
        if(state.magic<=1){
            waves.load(knobs);
            knobs.set(sml::Repeat,0.);
            restoreOutputs(1);++revision;armed=false;publish=true;
            requested=state.magic==1;return;
        }
        auto *tail=reinterpret_cast<unsigned char*>(&state)+sizeof state.magic;
        constexpr fl::ByteCount body=offsetof(Saved,number)-sizeof(state.magic);
        if(state.magic!=Saved{}.magic||fl::failed(stream->Read(tail,body,&n))||
           n!=body||(state.version<1||state.version>7)||state.run>1)return;
        if(state.version>=2){
            if(fl::failed(stream->Read(&state.number,4,&n))||n!=4||
               (state.number!=UINT32_MAX&&state.number>=Slots::max))return;
        }
        for(auto v:state.values)if(v>65536)return;
        if(state.version>=3){
            uint32_t data=0;
            if(fl::failed(stream->Read(&data,4,&n))||n!=4)return;
            if(state.version==3){
                // Version 1.2 stored a bitmask followed by up to eight
                // 2116-byte captions. Discard them and keep only routing
                // width. Never inspect or replay the old display data.
                if((data&~511u)||((data&256u)&&(data&1u)))return;
                std::array<unsigned char,2116> scratch{};
                for(unsigned bit=1;bit<=128;bit<<=1)if(data&bit){
                    if(fl::failed(stream->Read(scratch.data(),fl::ByteCount(scratch.size()),&n))||n!=scratch.size())return;
                }
                state.outputs=(data&254u)?8u:1u;
            }else if(state.version==5){
                if(data!=8||fl::failed(stream->Read(&old,sizeof old,&n))||n!=sizeof old||!old.valid())return;
                state.outputs=8;
            }else{
                if(data!=1&&data!=8)return;
                state.outputs=data;
            }
        }
        if(state.version>=6){
            if(fl::failed(stream->Read(&waves,sizeof waves,&n))||n!=sizeof waves||!waves.valid(state.outputs))return;
            if(state.version==7&&(fl::failed(stream->Read(&extra,sizeof extra,&n))||n!=sizeof extra||extra.repeat>1))return;
            if(waves.legacy&&(fl::failed(stream->Read(&old,sizeof old,&n))||n!=sizeof old||!old.valid()))return;
        }
        for(int i=0;i<sml::originalCount;i++)knobs.setFor(sml::listed[i],state.values[i]/65536.,sml::Wave::Random);
        waves.load(knobs);
        knobs.set(sml::Repeat,extra.repeat);
        if(state.number<Slots::max)renumber(int(state.number));
        restoreOutputs(state.outputs,(state.version==5||waves.legacy)?&old:nullptr);
        ++revision;armed=false;publish=true;
        requested=state.run!=0;
    }
    void GetName(int section,int i,int value,char* dest)override{
        if(!dest)return;
        dest[0]=0;
        if(section==7){
            if(i<0||unsigned(i)>=outputCount.load())return;
            const int n=lane.load()+1;
            if(i==0)std::snprintf(dest,256,"ID %02d",n);
            else std::snprintf(dest,256,"ID %02d  Legacy %02d",n,i+1);
            return;
        }
        if(i<0||i>=sml::exposedCount)return;
        auto p=sml::listed[i];
        if(section==0)std::snprintf(dest,256,"%s",sml::specs[p].name);
        if(section==1)sml::format(p,std::clamp(value,0,65536)/65536.,dest,256);
    }
    int ProcessEvent(int id,int value,int)override{
        if(id==0){double v=asFloat(value);if(v>=1.&&v<2000.)lastBpm=v;}
        return 0;
    }
    int ProcessParam(int i,int value,int flags)override{
        if(i<0||i>=sml::exposedCount)return 0;
        auto p=sml::listed[i];
        double norm=sml::norm(p,std::clamp(value,0,65536)/65536.);
        if(flags&fl::UpdateValue)knobs.set(p,norm);
        double result=(flags&fl::FromMIDI)&&!(flags&fl::GetValue)?norm:knobs.get(p);
        return int(std::lround(result*65536.));
    }
    void NewTick()override{
        if(!requested.load()||!enabled.load()||knobs.get(sml::Bypass)>.5){
            previous=-1;wasRepeating=false;
            armed.store(false,std::memory_order_release);
            status.store(RunState::Stopped,std::memory_order_release);
            return;
        }
        unsigned rev=revision.load();
        if(previousRevision!=rev){motion={};previousRevision=rev;previous=-1;wasRepeating=false;}
        const auto snapshot=knobs.snapshot();
        if(snapshot!=priorKnobs){
            priorKnobs=snapshot;tickConfig=sml::Config(snapshot);
            if(tickConfig.wave!=motion.oldWave)previous=-1;
        }
        const auto& cfg=tickConfig;
        const double tempo=lastBpm.load(),bar=lastBar.load(),spt=samplesPerTick.load();
        const double delta=spt>0?spt/sampleRate.load():60./(tempo*ppq.load());
        const bool transport=playing.load();
        const bool locked=cfg.sync&&transport,repeat=cfg.repeat&&transport;
        const double resolution=ppq.load();
        const bool moved=jump.load(std::memory_order_relaxed)&&jump.exchange(false);
        fl::Time time{};
        double signal=0.;
        if(repeat){
            // The local mixer clock follows the project, including seeks and
            // loop wraps. Do not integrate wall time or stopped preview ticks.
            notify(fl::MixingTime,fl::SongBeats,Word(&time));
            const double beat=SyncClock::songBeat(time.t,resolution,spt);
            double seconds=0.;
            if(!cfg.sync||cfg.jitter>0.){
                fl::Time ms{};
                notify(fl::MixingTime,fl::SongMilliseconds,Word(&ms));
                seconds=SyncClock::songSeconds(ms.t,beat,tempo);
            }
            signal=repeatMotion.step(motion,cfg,beat,seconds,tempo,bar,resolution,retrigger.load());
        }else{
            if(locked)notify(fl::MixingTime,0,Word(&time));
            const double beat=locked?SyncClock::position(time.t,resolution,spt,
                                                        cfg.smooth<=0.&&sml::hardEdges(cfg.wave)):0.;
            const double wrap=locked&&motion.wasLocked?
                SyncClock::wrapLength(motion.priorBeat,beat,resolution):0.;
            signal=motion.step(cfg,delta,beat,tempo,bar,locked,moved,retrigger.load(),wrap,0.,beat);
        }
        const bool resync=repeat&&(!wasRepeating||moved);
        wasRepeating=repeat;
        if(!std::isfinite(signal))return;
        int v=std::clamp(int(std::lround(65536.*signal)),0,65536);
        const double now=clock.now()+delta;
        const int level=sml::Scope::level(signal);
        if(previous<0){scope.clear();displayedWave.store(cfg.wave,std::memory_order_relaxed);}
        scope.write(now,level,sml::Scope::granularity(cfg.hz(tempo,bar),cfg.wave));
        clock.seconds.store(now,std::memory_order_relaxed);
        displayValue.store(v,std::memory_order_relaxed);
        status.store(RunState::Running,std::memory_order_release);armed.store(true,std::memory_order_release);
        // A new target needs an initial value even at Rate 0 or under Hold.
        if((publish.load(std::memory_order_relaxed)&&publish.exchange(false,std::memory_order_relaxed))||v!=previous||resync){
            previous=v;
            const unsigned count=outputCount.load(std::memory_order_acquire);
            for(unsigned j=0;j<count;++j)host->OnControllerChanged(tag,j,v);
        }
    }
};
}
