#pragma once
// 64-bit Fruity effect interface, SDK version 1.
// Field offsets and virtual-method order from the fpsdk 1.0.3 bindings.
// The plugin only calls the public host methods declared with arguments below.
#if defined(__APPLE__)
#include "macOS/Bridge.hpp"
#else
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objidl.h>
#include <commctrl.h>
namespace fl {
using Window=HWND;
using Switch=BOOL;
using Stream=IStream;
using ByteCount=ULONG;
inline constexpr int platformFlags=0;
inline bool failed(HRESULT result)noexcept{return FAILED(result);}
inline bool validCaption(const char* data,size_t n)noexcept{
    return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,data,int(n),nullptr,0)!=0;
}
}
#endif
#include <cstdint>
#include <cstring>
namespace fl {
using Word = intptr_t;
using Frame = float[2];
enum : int { ShowEditor=0, SetSampleRate=4, SetEnabled=11, SetPlaying=12, Seek=13, SetTimeSig=14, SetSamplesPerTick=20, GetParamInfo=26, ProjectLoaded=27, SetIOLatency=30 };
enum : int { Resized=2, NamesChanged=3, KillIntCtrl=25, MixingTime=36, SetDirty=48 };
// GT_LocalTime | GT_Beats / GT_AbsoluteMS. Both restart at the song origin.
inline constexpr Word SongBeats=0x80000000u,SongMilliseconds=0x80000001u;
enum : int { UpdateValue=1, GetValue=2, ShowHint=4, UpdateControl=16, FromMIDI=32 };
enum : int { WantTick=1<<5, NoProcess=1<<6, NewVoice=1<<21, NoSleep=1<<23 };
#pragma pack(push,4)
struct Info {
    int version;
    const char *name, *shortName;
    int flags, params, polyphony, controllers, voices, reserve[30];
};
struct TimeSig {int stepsPerBar, stepsPerBeat, ppq;};
struct Time {double t,t2;};
struct Entry {const char *name; int flags;};
#pragma pack(pop)
class Effect {
public:
    Word tag=0;
    Info* info=nullptr;
    Window editor=nullptr;
    Switch mono=0;
    int reserved[32]{};
    virtual void DestroyObject() { delete this; }
    virtual Word Dispatcher(Word,Word,Word)=0;
    virtual void Idle_Public(){}
    virtual void SaveRestoreState(Stream*,Switch)=0;
    virtual void GetName(int,int,int,char*)=0;
    virtual int ProcessEvent(int,int,int)=0;
    virtual int ProcessParam(int,int,int)=0;
    virtual void Eff_Render(Frame *in, Frame *out, int n) { if(out && in && in!=out && n>0) std::memmove(out,in,size_t(n)*sizeof(Frame)); }
    virtual void Gen_Render(Frame*,int&){}
    virtual Word TriggerVoice(void*,Word){return 0;}
    virtual void Voice_Release(Word){}
    virtual void Voice_Kill(Word){}
    virtual int Voice_ProcessEvent(Word,int,int,int){return 0;}
    virtual int Voice_Render(Word,Frame*,int&){return 0;}
    virtual void NewTick()=0;
    virtual void MIDITick(){}
    virtual void MIDIIn(int&){}
    virtual void MsgIn(Word){}
    virtual int OutputVoice_ProcessEvent(Word,int,int,int){return 0;}
    virtual void OutputVoice_Kill(Word){}
    virtual ~Effect()=default;
};
class Host {
public:
    int version,flags;
    void* app;
    void* tables[10];
    Frame* temp[4];
    int reserved[30];
    virtual Word Dispatcher(Word,Word,Word,Word)=0;
    virtual void OnParamChanged(Word,int,int)=0;
    virtual void OnHint(Word,const char*)=0;
private:
    virtual void unused03(){} virtual void unused04(){} virtual void unused05(){}
    virtual void unused06(){} virtual void unused07(){} virtual void unused08(){}
    virtual void unused09(){} virtual void unused10(){} virtual void unused11(){}
    virtual void unused12(){} virtual void unused13(){} virtual void unused14(){}
    virtual void unused15(){} virtual void unused16(){} virtual void unused17(){}
    virtual void unused18(){}
public:
    virtual void OnControllerChanged(Word,Word,Word)=0;
};
static_assert(sizeof(void*)==8 && sizeof(Info)==160 && sizeof(Effect)==168, "64-bit Fruity layout");
}
