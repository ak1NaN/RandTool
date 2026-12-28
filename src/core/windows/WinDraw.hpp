#pragma once
#include "WinHost.hpp"
#include "../Display.hpp"
#include <objidl.h>
#include <gdiplus.h>
#include <string>

namespace sml::win {
constexpr unsigned body=0xa8abb2,header=0xb7bac1,graph=0x20232b,light=0xb4b7c1,
    ink=0x191d23,yellow=0xffc24a,cyan=0x67e5f8,border=0x52565e,pale=0xd5d6d9;
inline std::wstring ascii(const char* s){return {s,s+std::strlen(s)};}
inline std::wstring pct(double n,bool sign=false){
    wchar_t buf[32]={};
    bool whole=std::abs(n*100.-std::round(n*100.))<.049;
    std::swprintf(buf,32,whole?L"%.0f%%":L"%.1f%%",100*n);
    return (sign&&n>0.?L"+":L"")+std::wstring(buf);
}
inline std::wstring rateLabel(double hz){
    wchar_t buf[32]={};std::swprintf(buf,32,hz>0&&hz<.1?L"%.3g Hz":L"%.2f Hz",hz);return buf;
}
inline std::wstring shown(Id p,const Config& c){
    switch(p){
        case Rate:return rateLabel(c.rate);
        case Division:return ascii(divisions[c.division].label);
        case Skew:return pct(c.skew,true);
        case PulseWidth:return pct(c.pulse);
        case Depth:return pct(c.depth);
        case Offset:return pct(c.offset,true);
        case Phase:return pct(c.phase);
        case Jitter:return pct(c.jitter);
        case Smooth:return pct(c.smooth/.2);
        case Minimum:return pct(c.lo);
        case Maximum:return pct(c.hi);
        default:return L"";
    }
}
struct TextKit {
    Gdiplus::FontFamily family{L"Segoe UI"};
    Gdiplus::FontFamily fallback{L"Tahoma"};
    // Bound the font cache per open editor. The canvas applies DPI scaling
    // via its transform so these unscaled fonts work for every window size.
    struct Style {float size=0;bool bold=false;std::unique_ptr<Gdiplus::Font> font;};
    std::array<Style,24> styles{};
    // Reuse the live and preview vertex buffer without consuming 16 KiB
    // of the host's stack on every paint.
    std::array<Gdiplus::PointF,2*Scope::capacity+4> points;
    Gdiplus::Font* get(float sz,bool bold){
        auto* freeSlot=&styles.back();
        for(auto& item:styles){
            if(!item.font){freeSlot=&item;break;}
            if(item.size==sz&&item.bold==bold)return item.font.get();
        }
        using namespace Gdiplus;
        auto* face=family.IsAvailable()?&family:(fallback.IsAvailable()?&fallback:FontFamily::GenericSansSerif());
        freeSlot->font=std::make_unique<Font>(face,sz,bold?FontStyleBold:FontStyleRegular,UnitPixel);
        freeSlot->size=sz;freeSlot->bold=bold;
        return freeSlot->font.get();
    }
};
class Canvas {
    Gdiplus::Graphics g;
    TextKit* shared;
    static Gdiplus::Color color(unsigned rgb){return Gdiplus::Color(0xff000000u|rgb);}
    void box(int x,int y,int w,int h,unsigned rgb){
        Gdiplus::SolidBrush b(color(rgb));g.FillRectangle(&b,x,y,w,h);
    }
    void frame(display::Box r,unsigned rgb,float thickness=1.f){
        Gdiplus::Pen p(color(rgb),thickness);
        g.DrawRectangle(&p,r.x+thickness*.5f,r.y+thickness*.5f,r.w-thickness,r.h-thickness);
    }
    void line(float x,float y,float a,float b,unsigned rgb,float weight=1.f){
        Gdiplus::Pen p(color(rgb),weight);g.DrawLine(&p,x,y,a,b);
    }
    void dot(float x,float y,float rad,unsigned rgb){
        Gdiplus::SolidBrush b(color(rgb));g.FillEllipse(&b,x-rad,y-rad,rad*2,rad*2);
    }
    void label(const std::wstring& s,display::Box b,float size,unsigned rgb,int alignment=0,bool bold=false){
        using namespace Gdiplus;
        auto* font=shared->get(size,bold);
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        // Reserve two pixels at each aligned edge. Four-digit IDs, long rates
        // and decimal percentages must remain readable at the smallest size.
        const float margin=alignment?2.f:0.f;
        const float available=b.w-2*margin;
        if(float(s.size())*size*.68f>=available-2.f){
            RectF measured;
            if(g.MeasureString(s.c_str(),int(s.size()),font,PointF(0,0),&fmt,&measured)==Ok&&
               measured.Width>available-1.f){
                float fit=std::max(10.f,std::floor(size*(available-1.f)/measured.Width*2.f)*.5f);
                if(fit<size)font=shared->get(fit,bold);
            }
        }
        fmt.SetAlignment(alignment<0?StringAlignmentNear:alignment>0?StringAlignmentFar:StringAlignmentCenter);
        fmt.SetLineAlignment(StringAlignmentCenter);fmt.SetTrimming(StringTrimmingNone);
        SolidBrush brush(color(rgb));
        g.DrawString(s.c_str(),int(s.size()),font,RectF(b.x+margin,float(b.y),available,float(b.h)),&fmt,&brush);
    }
    void button(int index,const wchar_t* name,bool selected=false,bool enabled=true){
        auto r=buttons[index];
        unsigned accent=index==MapButton?yellow:cyan;
        if(index<=RunButton){
            if(selected)box(r.x,r.y,r.w,r.h,accent);
            else frame(r,enabled?accent:border,1.7f);
            label(name,r,15,selected?graph:accent,0,true);return;
        }
        box(r.x,r.y,r.w,r.h,selected?yellow:pale);frame(r,border);
        label(name,r,14.f,enabled?ink:border,0,true);
    }
    void knob(int i,const Values& values,const Config& c){
        using namespace Gdiplus;
        Id p=display::control(i,c);auto r=display::dials[i];
        float x=r.x+r.w*.5f,y=296.f;
        double level=values[p];float angle=float((level-.5)*1.52*pi);
        label(i==0?L"Rate":(i==1?L"Depth":L"Offset"),{r.x,246,r.w,23},15,ink,0,true);
        Pen base(color(ink),3.2f),value(color(cyan),3.2f);
        float start=p==Offset?.5f:0.f;
        g.DrawArc(&base,x-22.5f,y-22.5f,45.f,45.f,-226.8f,273.6f);
        g.DrawArc(&value,x-22.5f,y-22.5f,45.f,45.f,-226.8f+start*273.6f,float(level-start)*273.6f);
        line(x,y,x+18*std::sin(angle),y-18*std::cos(angle),ink,3.6f);
        label(shown(p,c),{r.x,319,r.w,23},15,ink,0,true);
    }
public:
    explicit Canvas(Gdiplus::Bitmap* b,TextKit* fonts):g(b),shared(fonts){
        g.ScaleTransform(float(b->GetWidth())/width,float(b->GetHeight())/height);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    }
    void waveform(const Runtime& r,const Config& c,int level){
        const bool live=level>=0;
        using namespace Gdiplus;
        box(8,76,464,108,graph);line(9,130.5f,471,130.5f,0x62646b);
        double hz=c.hz(r.lastBpm.load(),r.lastBar.load());
        auto& points=shared->points;int n=0;
        auto vertex=[&](double x,int value){
            if(size_t(n)<points.size())points[n++]={float(9.+462.*x),float(178.-96.*value/Scope::maximum)};
        };
        if(live)r.scope.trace(uint64_t(r.clock.now()*1000),Scope::span(hz,c.wave),c.smooth>0.||!hardEdges(c.wave),vertex);
        else display::preview(c,hz,vertex);
        if(live&&n)points[0].Y=float(178.-96.*level/65536.);
        Pen pen(color(c.bypassed?display::bypassGray:yellow),2.3f);pen.SetLineJoin(LineJoinRound);
        if(n>=2)g.DrawLines(&pen,points.data(),n);
        if(live&&n)dot(469,points[0].Y,3,yellow);
    }
    void value(int v){
        box(390,45,74,28,graph);
        label(v>=0?pct(v/65536.):L"—",{391,47,70,22},15,yellow,1,true);
    }
    void arrow(float x,float y){
        line(x-4,y-2,x,y+2,yellow,1.65f);line(x,y+2,x+4,y-2,yellow,1.65f);
    }
    void mapState(bool confirmClear,Wave wave=Wave::Random){
        box(13,42,108,32,graph);
        if(confirmClear){button(MapButton,L"Clear All",true);return;}
        frame(buttons[MapButton],yellow,1.7f);
        label(ascii(waves[unsigned(wave)]),{19,45,78,26},15,yellow,0,true);
        arrow(104,58);
    }
    void modeControl(const Config& c){
        if(hasSeed(c.wave)){
            label(L"Seed",{17,187,51,23},14,light,-1);
            if(c.repeat)box(repeatBox.x,repeatBox.y,repeatBox.w,repeatBox.h,yellow);
            else frame(repeatBox,0x858993);
            label(L"Repeat",repeatBox,12.5f,c.repeat?graph:pale,0,true);
            label(std::to_wstring(c.seed),buttons[Reseed],15,yellow,-1,true);
            Gdiplus::Pen turn(color(yellow),1.7f);
            g.DrawArc(&turn,94,216,12,12,20.f,292.f);
            line(104,217,100,217,yellow,1.5f);line(104,217,104,213,yellow,1.5f);
        }else if(c.wave==Wave::Sine){
            label(L"Alignment",{17,187,112,23},14,light,-1);
            const int i=phaseChoice(c.phase);
            label(i<0?L"Custom":ascii(phases[i]),buttons[Reseed],15,yellow,-1,true);
            arrow(104,222);
        }else{
            const bool square=c.wave==Wave::Square;
            label(square?L"Pulse Width":L"Shape",{17,187,118,23},14,light,-1);
            label(shown(square?PulseWidth:Skew,c),{17,209,61,23},14.5f,yellow,-1,true);
            float tip=float(85.+38.*(square?(c.pulse-.04)/.92:(c.skew+1.)*.5));
            line(85,221,123,221,border,2);line(square?85:104,221,tip,221,yellow,2);dot(tip,221,2.6f,yellow);
        }
    }
    void full(const Runtime& r,const Values& v,const Config& c,const std::wstring& status,bool warn,bool confirmClear){
        const int level=tracing(r)?r.displayValue.load():-1;
        box(0,0,width,height,body);box(0,0,width,33,header);line(0,32.5f,480,32.5f,border);
        dot(19,16,9,border);dot(19,16,7.5f,c.bypassed?display::bypassGray:yellow);
        label(L"RAND Tool",{33,4,88,24},15,ink,-1,true);
        const int lane=r.lane.load();
        const auto name=lane<0?std::wstring(L"Auto"):(lane<9?L"ID 0":L"ID ")+std::to_wstring(lane+1);
        label(name,{123,6,57,21},12.5f,ink,0,true);
        label(status,{198,4,270,24},12.75f,warn?0x802f0b:0x353b43,1);
        box(8,38,464,202,graph);
        const bool available=!c.bypassed&&r.enabled.load();
        mapState(confirmClear,c.wave);
        button(RunButton,r.requested.load()?L"Stop":L"Run",r.requested.load(),available);
        for(int j=0;j<2;j++){
            auto b=display::dials[6+j];
            label(j?L"Max":L"Min",{b.x+3,48,37,20},13.5f,light,-1);
            label(shown(j?Maximum:Minimum,c),{b.x+32,48,58,20},13.5f,cyan,1,true);
        }
        line(386.5f,47,386.5f,69,border);
        value(level);waveform(r,c,level);
        modeControl(c);
        for(int i:{4,5}){
            int x=display::dials[i].x+5;auto p=display::controls[i];
            label(i==4?L"Jitter":L"Smooth",{x,187,102,23},14,light,-1);
            label(shown(p,c),{x,209,60,23},14.5f,yellow,-1,true);
            float tip=float(x+58.+v[p]*36.);
            line(x+58,221,x+94,221,border,2);
            line(x+58,221,tip,221,yellow,2);dot(tip,221,2.6f,yellow);
        }
        for(int i=0;i<3;i++)knob(i,v,c);
        button(HzButton,L"Hz",!c.sync);button(SyncButton,L"Sync",c.sync);
        button(FastButton,L"×10",c.fast,!c.sync);
        label(L"Phase",{370,246,90,23},15,ink,0,true);
        display::Box phase={370,272,91,25};box(370,272,91,25,pale);frame(phase,border);
        label(shown(Phase,c),phase,14,ink);line(372,295,float(372+87*c.phase),295,ink,1.4f);
        button(HoldButton,L"Hold",c.hold);button(Retrigger,L"R",false,(!c.sync||!c.evolving)&&!(c.repeat&&r.playing.load()));
        line(465,346,476,335,border,1.2f);line(470,346,476,340,border,1.2f);
    }
};
}
