#pragma once
#include "../Engine.hpp"
#include "../core/Resize.hpp"
#include "../core/Display.hpp"
#include <chrono>

// All input is measured on the same 528 x 384 canvas as the renderer.
namespace sml::ui {
using Runtime=run::Processor;
using RunState=run::RunState;
using display::Box;
enum Button:int {MapButton,RunButton,HzButton,SyncButton,FastButton,HoldButton,Retrigger,Reseed,PowerButton,buttonCount};
enum class Menu {None,Waveform,SeedInput};
constexpr Box modeBox{290,50,220,34};
constexpr Box seedTitle{290,51,47,32},seedEntry{337,53,65,28},seedArrow{402,51,28,32};
constexpr Box repeatBox{433,54,76,26};
constexpr int manualSeed=buttonCount,repeatButton=buttonCount+1;
constexpr Box buttons[buttonCount]={{16,208,117,56},{20,54,57,26},{129,282,38,26},{129,314,38,26},
    {126,346,68,26},{409,336,54,26},{469,336,26,26},modeBox,display::power};
template<size_t N>int hit(const Box (&boxes)[N],int x,int y)noexcept{
    for(size_t j=0;j<N;++j)if(boxes[j].contains(x,y))return int(j);
    return -1;
}
constexpr int paintInterval(bool moving,bool visible)noexcept{
    return !visible?120:moving?16:60;
}
inline bool tracing(const Runtime& r)noexcept{
    auto state=r.status.load();
    return r.knobs.get(Bypass)<.5&&r.armed.load()&&
           (state==RunState::Running||state==RunState::Coast);
}
struct Panel {
    Runtime* runtime=nullptr;
    Wave downWave=Wave::Random;
    bool pendingClear=false,rightHeld=false;
    unsigned clearRevision=0,downRevision=0,seenRevision=0;
    int drag=-1,button=-1,focus=-1;
    double originY=0;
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
    void cancel()noexcept{focus=-1;pendingClear=false;endGesture();}
    void report(const char* message){
        if(runtime)runtime->host->OnHint(runtime->tag,message);
    }
    int target(int x,int y)const noexcept{
        if(!modeBox.contains(x,y))return hit(buttons,x,y);
        if(!hasSeed(downWave))return downWave==Wave::Sine?-1:Reseed;
        if(repeatBox.contains(x,y))return repeatButton;
        if(seedTitle.contains(x,y)||seedEntry.contains(x,y))return manualSeed;
        return seedArrow.contains(x,y)?Reseed:-1;
    }
    int pressed()const noexcept{return rightHeld?-1:button;}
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
    void down(int x,int y,bool twice,bool right,double windowY){
        if(!runtime)return;
        checkRevision();endGesture();focus=-1;
        downWave=runtime->knobs.active();
        const int key=target(x,y);
        if(key!=MapButton)pendingClear=false;
        if(right&&key!=MapButton)return;
        // The first click of a double-click must never advance the generator.
        if(key==manualSeed&&!twice){
            report("Double-click Seed to type 0-65535. Click the arrow to randomize.");
            return;
        }
        if(key==Reseed&&(hasSkew(downWave)||downWave==Wave::Square)){
            editing=downWave==Wave::Square?PulseWidth:Skew;
            if(twice){runtime->edit(editing,specs[editing].start);return;}
            drag=display::dialCount;originY=windowY;originValue=runtime->knobs.get(editing);return;
        }
        if(key>=0){
            if(key==FastButton&&runtime->knobs.get(Sync)>.5)return;
            if(key==Retrigger&&(runtime->knobs.get(Bypass)>.5||
                (runtime->knobs.get(Sync)>.5&&runtime->evolving.load())||
                (hasSeed(downWave)&&runtime->knobs.get(Repeat)>.5&&runtime->playing.load())))return;
            downRevision=runtime->revision.load();button=key;rightHeld=right;return;
        }
        int i=hit(display::dials,x,y);if(i<0)return;
        editing=display::control(i,Config(runtime->knobs.snapshot()));
        if(!display::editable(editing,downWave))return;
        focus=i;
        if(twice){runtime->edit(editing,specs[editing].start);return;}
        drag=i;originY=windowY;originValue=runtime->knobs.get(editing);
        return;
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
        }
        if(match)clicked(key,right);
        else if(key==MapButton)pendingClear=false;
        return Menu::None;
    }
    void move(double y,bool shift){
        if(!runtime||checkRevision()||drag<0)return;
        if(downWave!=runtime->knobs.active()){cancel();return;}
        // Window coordinates are logical points, independent of canvas zoom
        // and backing scale. Positive y is up on this logical canvas.
        originValue=std::clamp(originValue+(y-originY)/(shift?1270.:127.),0.,1.);originY=y;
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
        if(!display::editable(p,w))return;
        int count=specs[p].n;double delta=count?1./count:(shift?.001:.01);
        runtime->edit(p,runtime->knobs.get(p)+std::copysign(delta,deltaY));
    }
};
}
