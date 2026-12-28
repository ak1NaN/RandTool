#pragma once
#include "../Engine.hpp"
#include "../core/Resize.hpp"
#include "../core/Display.hpp"
#include <chrono>

// Logical coordinates, gesture semantics and hints follow 1.5.1 on Windows.
namespace sml::mac {
using Runtime=run::Processor;
using RunState=run::RunState;
using display::Box;
enum Button:int {MapButton,RunButton,HzButton,SyncButton,FastButton,HoldButton,Retrigger,Reseed,PowerButton,buttonCount};
enum class Menu {None,Waveform,Alignment,SeedInput};
constexpr Box modeBox{16,186,120,52};
constexpr Box seedTitle{16,186,53,24},seedEntry{16,210,68,28},seedArrow{84,210,36,28};
constexpr Box repeatBox{69,189,62,20};
constexpr int manualSeed=buttonCount,repeatButton=buttonCount+1;
constexpr const char* phases[]={"Rise","Peak","Fall","Trough"};
inline int phaseChoice(double phase)noexcept{
    int i=int(std::lround(phase*4));
    return std::abs(phase*4-i)<1.e-6?(i&3):-1;
}
constexpr Box buttons[buttonCount]={{16,45,102,26},{126,45,59,26},{115,253,46,24},{115,281,46,24},
    {114,311,52,23},{370,309,58,25},{436,309,25,25},{19,210,108,25},display::power};
template<size_t N>int hit(const Box (&boxes)[N],int x,int y)noexcept{
    for(size_t j=0;j<N;++j)if(boxes[j].contains(x,y))return int(j);
    return -1;
}
constexpr int paintInterval(bool moving,bool visible,int pixels)noexcept{
    return !visible?120:!moving?60:pixels>960?30:15;
}
inline bool tracing(const Runtime& r)noexcept{
    auto state=r.status.load();
    return r.knobs.get(Bypass)<.5&&r.armed.load()&&r.displayedWave.load()==r.knobs.active()&&r.displayValue.load()>=0&&
           (state==RunState::Running||state==RunState::Coast);
}
struct Panel {
    Runtime* runtime=nullptr;
    Wave downWave=Wave::Random;
    bool pendingClear=false,rightHeld=false;
    unsigned clearRevision=0,downRevision=0,seenRevision=0;
    int drag=-1,button=-1,originY=0;
    Id editing=Rate;
    double originValue=0;
    void bind(Runtime* r)noexcept{
        cancel();
        runtime=r;
        seenRevision=r?r->revision.load():0;
    }
    bool checkRevision()noexcept{
        if(!runtime||seenRevision==runtime->revision.load())return false;
        seenRevision=runtime->revision.load();
        cancel();return true;
    }
    void endGesture()noexcept{drag=button=-1;rightHeld=false;}
    void cancel()noexcept{pendingClear=false;endGesture();}
    void report(const char* message){
        if(runtime)runtime->host->OnHint(runtime->tag,message);
    }
    int target(int x,int y)const noexcept{
        if(!modeBox.contains(x,y))return hit(buttons,x,y);
        if(!hasSeed(downWave))return Reseed;
        if(repeatBox.contains(x,y))return repeatButton;
        if(seedTitle.contains(x,y)||seedEntry.contains(x,y))return manualSeed;
        return seedArrow.contains(x,y)?Reseed:-1;
    }
    void clicked(int key,bool right){
        if(!runtime)return;
        Runtime& r=*runtime;
        if(key==MapButton){
            if(right){
                pendingClear=!pendingClear;
                clearRevision=r.revision.load();
                report(pendingClear?"Left-click Clear All to unlink this instance. Right-click to cancel.":"Clear canceled");
                return;
            }
            if(!pendingClear)return;
            pendingClear=false;
            if(clearRevision==r.revision.load()&&r.clearLinks()&&runtime==&r){
                char text[80]{};
                std::snprintf(text,sizeof text,"Links cleared for ID %02d",r.lane.load()+1);
                report(text);
            }
            return;
        }
        pendingClear=false;
        if(right)return;
        const Config c(r.knobs.snapshot());
        switch(key){
            case PowerButton:r.edit(Bypass,!c.bypassed);break;
            case RunButton:
                if(r.requested){r.setRun(false);report("Stopped - links retained");}
                else if(!c.bypassed&&r.enabled.load()){r.setRun(true);report("Running");}
                break;
            case HzButton:r.edit(Sync,0);break;
            case SyncButton:r.edit(Sync,1);break;
            case FastButton:if(!c.sync)r.edit(Boost,!c.fast);break;
            case HoldButton:r.edit(Hold,!c.hold);break;
            case Retrigger:
                if((!c.sync||!r.evolving.load())&&!(c.repeat&&r.playing.load()))++r.retrigger;
                break;
            case repeatButton:
                if(!hasSeed(c.wave))break;
                r.edit(Repeat,!c.repeat);
                report(c.repeat?"Repeat off - keep drawing new values":"Repeat on - follow the song position during playback");
                break;
            case Reseed:{
                if(!hasSeed(c.wave))break;
                const auto now=std::chrono::steady_clock::now().time_since_epoch();
                const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
                const uint32_t step=1u+mixBits(uint32_t(ms))%65535u;
                r.edit(Seed,fromPlain(Seed,(c.seed+step)&65535u));break;
            }
            default:break;
        }
    }
    // True requests the Hz / musical rate menu from AppKit.
    bool down(int x,int y,bool twice,bool right){
        if(!runtime)return false;
        checkRevision();endGesture();
        downWave=runtime->knobs.active();
        const int key=target(x,y);
        if(key!=MapButton)pendingClear=false;
        if(right&&key!=MapButton)return display::dials[0].contains(x,y);
        // The first click of a double-click must never advance the generator.
        if(key==manualSeed&&!twice){
            report("Double-click Seed to type 0-65535. Click the arrow to randomize.");
            return false;
        }
        if(key==Reseed&&(hasSkew(downWave)||downWave==Wave::Square)){
            editing=downWave==Wave::Square?PulseWidth:Skew;
            if(twice){runtime->edit(editing,specs[editing].start);return false;}
            drag=display::dialCount;originY=y;originValue=runtime->knobs.get(editing);return false;
        }
        if(key>=0){
            downRevision=runtime->revision.load();button=key;rightHeld=right;return false;
        }
        int i=hit(display::dials,x,y);if(i<0)return false;
        if(i==0&&(y<270||y>318))return true;
        editing=display::control(i,Config(runtime->knobs.snapshot()));
        if(twice){runtime->edit(editing,specs[editing].start);return false;}
        drag=i;originY=y;originValue=runtime->knobs.get(editing);
        return false;
    }
    Menu up(int x,int y,bool right){
        if(!runtime||checkRevision())return Menu::None;
        if(button>=0&&(right!=rightHeld||downWave!=runtime->knobs.active())){cancel();return Menu::None;}
        int key=button;
        const bool match=key>=0&&key==target(x,y)&&downRevision==runtime->revision.load();
        endGesture();
        if(match&&!right){
            if(key==MapButton&&!pendingClear)return Menu::Waveform;
            if(key==manualSeed)return Menu::SeedInput;
            if(key==Reseed&&downWave==Wave::Sine)return Menu::Alignment;
        }
        if(match)clicked(key,right);
        else if(key==MapButton)pendingClear=false;
        return Menu::None;
    }
    void move(int y,bool shift){
        if(!runtime||checkRevision()||drag<0)return;
        if(downWave!=runtime->knobs.active()){cancel();return;}
        originValue=std::clamp(originValue+(originY-y)/(shift?1300.:130.),0.,1.);originY=y;
        if(norm(editing,originValue)!=runtime->knobs.get(editing))runtime->edit(editing,originValue);
    }
    void wheel(int x,int y,double deltaY,bool shift){
        if(!runtime||checkRevision()||drag>=0||deltaY==0)return;
        pendingClear=false;
        const auto w=runtime->knobs.active();
        int i=hit(display::dials,x,y);
        Id p;
        if(modeBox.contains(x,y)&&(hasSkew(w)||w==Wave::Square))p=w==Wave::Square?PulseWidth:Skew;
        else if(i>=0)p=display::control(i,Config(runtime->knobs.snapshot()));
        else return;
        int count=specs[p].n;double delta=count?1./count:(shift?.001:.01);
        runtime->edit(p,runtime->knobs.get(p)+std::copysign(delta,deltaY));
    }
};
}
