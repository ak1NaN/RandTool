#pragma once
#include "Panel.hpp"
#include "../fonts/Glyphs.hpp"

#include <cwchar>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

namespace sml::win {

using Runtime=run::Processor;
using Logic=ui::Panel;
using namespace sml::ui;
using Color=reui::Color;
using Theme=reui::Theme;
using Palette=reui::Palette;
using Box=display::Box;
struct Rect {double x,y,w,h;};
inline Rect rect(Box b){return {double(b.x),double(b.y),double(b.w),double(b.h)};}
inline Rect inset(Rect r,double x,double y){return {r.x+x,r.y+y,r.w-2*x,r.h-2*y};}
constexpr Rect waveBounds{12,86,504,120},mapBounds{16,208,117,56};
}
#include "Raster.hpp"
#include "FontMasks.hpp"
namespace sml::win {
inline COLORREF nativeColor(Color c){return RGB(c>>16,(c>>8)&255,c&255);}
inline std::wstring ascii(const char* p){return std::wstring(p,p+std::strlen(p));}
template<class... A>std::wstring format(const wchar_t* pattern,A... args){
    wchar_t buffer[64]{};
    const auto n=std::swprintf(buffer,std::size(buffer),pattern,args...);
    return n>0?std::wstring(buffer,size_t(n)):L"";
}
inline std::wstring pct(double v,bool sign=false){
    const bool whole=std::abs(v*100.-std::round(v*100.))<.049;
    return (sign&&v>0.?L"+":L"")+format(whole?L"%.0f %%":L"%.1f %%",v*100.);
}
inline std::wstring shown(Id p,const Config& c){
    switch(p){
        case Rate:{double hz=c.fast?c.rate*.1:c.rate;
            return format(hz>=9.995?L"%.1f Hz":L"%.2f Hz",hz);}
        case Division:return ascii(divisions[c.division].label);
        case Depth:return format(c.depth>=.9995?L"%.0f %%":L"%.1f %%",c.depth*100.);
        case Offset:return pct(c.offset);
        case Phase:return pct(c.phase);
        case WaveShape:return format(L"%.0f %%",std::round(c.bend*100.));
        case Steps:return c.steps?std::to_wstring(c.steps):L"Off";
        case Skew:return pct(c.skew,true);
        case PulseWidth:return pct(c.pulse);
        case Jitter:return pct(c.jitter);
        case Smooth:return pct(c.smooth/.2);
        case Minimum:return pct(c.lo);
        case Maximum:return pct(c.hi);
        default:return L"";
    }
}
inline unsigned changedDials(const Values& previous,const Values& current){
    unsigned mask=0;
    for(unsigned i=0;i<Count;++i){
        if(previous[i]==current[i])continue;
        switch(i){
            case Rate:case Division:mask|=1;break;
            case Depth:mask|=2;break;
            case Offset:mask|=4;break;
            default:return 0;
        }
    }
    return mask;
}

// Draw straight into a top-down DIB. The host only blits dirty rectangles.
// Do not keep a window DC while the editor is hidden.
struct Surface {
    HDC dc=nullptr;
    HBITMAP dib=nullptr;
    HGDIOBJ prior=nullptr;
    uint32_t* pixels=nullptr;
    int w,h;
    const FontMasks::View fontPage;
    Surface(int px,int py):w(px),h(py),fontPage(FontMasks::acquire(px)){
        BITMAPINFO bi{};
        auto& b=bi.bmiHeader;
        b.biSize=sizeof b;b.biWidth=w;b.biHeight=-h;b.biPlanes=1;
        b.biBitCount=32;b.biCompression=BI_RGB;
        void* buffer=nullptr;
        dc=CreateCompatibleDC(nullptr);
        if(!dc)return;
        dib=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&buffer,nullptr,0);
        if(!dib||!buffer)return;
        prior=SelectObject(dc,dib);
        if(!prior||prior==HGDI_ERROR)return;
        pixels=static_cast<uint32_t*>(buffer);
    }
    ~Surface(){
        if(prior&&prior!=HGDI_ERROR)SelectObject(dc,prior);
        if(dib)DeleteObject(dib);
        if(dc)DeleteDC(dc);
    }
    Surface(const Surface&)=delete;
    Surface& operator=(const Surface&)=delete;
};

struct Font {
    bool bold;
    double unit,gap;
    explicit Font(bool strong):bold(strong),unit((bold?reui::titleSize:reui::textSize)/2048.),
        gap(bold?reui::strongSpacing:reui::regularSpacing){}
    const glyphs::Glyph* find(int c)const{
        auto first=bold?std::begin(glyphs::BoldGlyphs):std::begin(glyphs::RegularGlyphs);
        auto last=bold?std::end(glyphs::BoldGlyphs):std::end(glyphs::RegularGlyphs);
        auto it=std::lower_bound(first,last,c,[](const auto& a,int b){return a.code<b;});
        return it!=last&&it->code==c?it:nullptr;
    }
    int pair(int left,int right)const{
        const int key=(left<<8)|right;
        auto first=bold?std::begin(glyphs::BoldKern):std::begin(glyphs::RegularKern);
        auto last=bold?std::end(glyphs::BoldKern):std::end(glyphs::RegularKern);
        auto it=std::lower_bound(first,last,key,[](const auto& a,int b){return a.key<b;});
        return it!=last&&it->key==key?it->distance:0;
    }
    template<class F>double shape(std::wstring_view s,F output)const{
        double x=0.;int prev=0;
        for(int c:s){
            const auto* glyph=find(c);
            if(!glyph)continue;
            if(prev)x+=gap+unit*pair(prev,c);
            output(*glyph,x);
            x+=glyph->advance*unit;
            prev=c;
        }
        return prev?x+gap:x;
    }
    double measure(std::wstring_view s)const{
        return shape(s,[](const auto&,double){});
    }
};
inline double measure(std::wstring_view s){return Font(false).measure(s);}

// Device labels and changing numbers use the same font data. File names and user
// input are rendered by native Win32 controls. No installed font is required.
struct Canvas:Raster {
    const Palette& t;
    const FontMasks* masks;
    bool enabled=true;
    int pressed=-1,dragging=-1;
    explicit Canvas(Surface& s,Theme theme):Raster(s.pixels,s.w,s.h,width,height),t(reui::colors(theme)),masks(s.fontPage.get()){}
    void label(std::wstring_view text,double x,double y,Color color,int align=-1,double maxWidth=0,bool strong=false){
        if(text.empty())return;
        const Font font(strong);
        const double w=font.measure(text);
        const double fit=(maxWidth>0&&w>maxWidth)?maxWidth/w:1.;
        x-=(align<0?0.:align>0?1.:.5)*w*fit;
        // Match the flipped layout: rounded ascender minus half the line
        // height and the same optical offset as the original label.
        const double base=(y+(strong?6.7:6.2))*sy;
        // Quantize against the unflipped device grid. Coordinates just
        // below a boundary snap forward by the same subpixel tolerance.
        constexpr double snap=1./1024.;
        const int baseline=int(std::ceil(base-snap))-1;
        // Only a few variable-width numeric fields need compression.
        // Round the bitmap size only, never the text width or positions.
        const bool compact=fit>=.88&&fit<1.&&text.find_first_not_of(L"0123456789.")==std::wstring_view::npos;
        const auto faceId=FontMasks::face(compact?std::round(fit*50.)/50.:fit,strong,color);
        const auto* outlines=strong?glyphs::BoldPoints:glyphs::RegularPoints;
        font.shape(text,[&](const glyphs::Glyph& ch,double dx){
            if(!ch.count)return;
            const double origin=(x+dx*fit)*sx;
            if(masks&&masks->draw(*this,faceId,ch.code,origin+snap,baseline,color))return;
            // Retain the same Inter outlines at custom DPI values.
            const double unitX=.5*font.unit*fit*sx,unitY=.5*font.unit*sy;
            Area mask(*this,origin-4.*sx,base-19.*sy,origin+(ch.advance*font.unit*fit+4.)*sx,base+6.*sy);
            auto point=[&](int n){
                const auto& p=outlines[ch.first+n];
                return XY{origin+p.x*unitX,base+p.y*unitY};
            };
            XY last{},start{};
            for(unsigned i=0;i<ch.count;i++){
                const XY p=point(i);
                switch(outlines[ch.first+i].type&7){
                    case 0:last=start=p;break;
                    case 1:mask.edge(last,p);last=p;break;
                    case 3:{
                        const XY a=last,b=p,c=point(i+1),d=point(i+2);i+=2;
                        const double dx2=std::max(std::abs(a.x-2*b.x+c.x),std::abs(b.x-2*c.x+d.x));
                        const double dy2=std::max(std::abs(a.y-2*b.y+c.y),std::abs(b.y-2*c.y+d.y));
                        const int steps=std::max(2,int(std::ceil(std::sqrt((dx2+dy2)*10.))));
                        for(int j=1;j<=steps;++j){
                            const double v=double(j)/steps,u=1.-v;
                            XY q{u*u*u*a.x+3*u*u*v*b.x+3*u*v*v*c.x+v*v*v*d.x,
                                 u*u*u*a.y+3*u*u*v*b.y+3*u*v*v*c.y+v*v*v*d.y};
                            mask.edge(last,q);last=q;
                        }
                        break;
                    }
                }
                if(outlines[ch.first+i].type&128)mask.edge(last,start);
            }
            mask.fill(color,strong?1.18:1.27);
        });
    }
    Color warm()const{return enabled?t.orange:t.off;}
    Color cold()const{return enabled?t.cyan:t.off;}
    // Short, neutral corners are local to the control being adjusted.
    // No persistent selection color on the title or on the panel.
    void corners(Box b,Color ink){
        for(int i:{-1,1})for(int j:{-1,1}){
            const double x=b.x+(i>0?b.w:0),y=b.y+(j>0?b.h:0);
            line(x-i*5,y,x,y,ink,1.6);line(x,y,x,y-j*5,ink,1.6);
        }
    }
    void gesture(const Config& c){
        if(dragging>=0){
            if(dragging<3){
                const auto d=display::dials[dragging];
                const int w=dragging==0?90:dragging==1?86:68;
                corners({d.x+d.w/2-w/2,274,w,96},t.text);
            }else if(dragging==3){
                const auto field=inset(rect(display::phaseField),-1,-1);
                frame(field,t.text,2.);
            }
            else if(dragging<display::dialCount){
                auto d=display::dials[dragging];
                if(dragging==6||dragging==7)corners({d.x+1,53,d.w-2,28},t.caption);
                else corners({d.x+3,236,dragging==9?48:62,26},warm());
            }else corners({426,53,84,28},t.caption);
        }else if(pressed==repeatButton)corners(repeatBox,t.caption);
        else if(pressed==Reseed){
            if(hasSeed(c.wave))corners(seedArrow,t.caption);
            else corners({410,53,99,28},t.caption);
        }else if(pressed==MapButton)corners({17,236,111,26},t.caption);
        else if(pressed==PowerButton)corners({8,6,30,30},t.text);
        else if(pressed==FastButton)corners({126,347,24,24},t.text);
        else if(pressed>=RunButton&&pressed<=HoldButton)
            corners(buttons[pressed],pressed==RunButton?t.caption:t.text);
    }
    void button(Box b,std::wstring_view name,bool selected,bool available=true){
        const bool active=enabled&&available;
        box(rect(b),t.edge);box(inset(rect(b),2,2),selected?(active?t.accent:t.off):t.field);
        label(name,b.x+b.w*.5,b.y+b.h*.5,selected?t.ink:active?t.text:t.off,0,b.w-7);
    }
    void knob(int index,const Values& v,const Config& c){
        constexpr double y=325;
        const wchar_t* labels[]={L"Rate",L"Depth",L"Offset",L"Phase"};
        const auto b=display::dials[index];
        const double x=b.x+b.w*.5;
        const Id id=display::control(index,c);
        label(labels[index],x,285,t.text,0,b.w-2);
        label(shown(id,c),x,y+34,t.text,0,b.w-2);
        constexpr double top=-pi*.5,span=150*pi/180.;
        const double angle=top+(2.*v[id]-1.)*span;
        const Color fill=enabled?t.cyan:t.off,base=enabled?t.ink:t.divider;
        if(id==Offset){
            if(angle>top){
                arc(x,y,24,top-span,top,base,4.6);
                arc(x,y,24,top,angle-.08,fill,4.6);
                arc(x,y,24,angle+.08,top+span,base,4.6);
            }else{
                arc(x,y,24,top-span,angle-.08,base,4.6);
                arc(x,y,24,angle+.08,top,fill,4.6);
                arc(x,y,24,top,top+span,base,4.6);
            }

        }else{
            arc(x,y,24,top-span,angle-.08,fill,4.6);arc(x,y,24,angle+.08,top+span,base,4.6);
        }
        line(x,y,x+24*std::cos(angle),y+24*std::sin(angle),base,4.7,true);
    }
    void title(const Runtime& r,const Config& c){
        box(Rect{0,0,width,height},t.outside);
        rounded({4,4,520,376},t.body,6);
        const auto state=clip;clip.y1=int(std::lround(38*sy));
        rounded({4,4,520,55},t.title,6);clip=state;
        dot(23,21,13,t.edge);dot(23,21,11,c.bypassed?0x888888:0xffc000);
        label(L"RE RAND Tool",44,21,t.text,-1,148,true);
        const int lane=r.lane.load();
        label(lane<0?L"Auto":format(L"ID %02d",lane+1),202,21,t.text,-1,82);
        for(double x:{440.,472.,504.}){dot(x,21,13,t.edge);dot(x,21,11,t.body);}
        arc(440,21,6,-.12,1.76,t.text,2.);arc(440,21,6,pi-.12,pi+1.76,t.text,2.);
        tri(434,20,6,4.7,t.text);tri(446,22,6,-4.7,t.text);
        box(Rect{465,14,14,14},t.text);box(Rect{468,15,8,5},t.body);
        for(double x:{497.,504.,511.})dot(x,21,1.9,t.text);
    }
    void waveform(const Runtime& r,const Config& c){
        // All redraws start with a fresh, opaque scope. Quantize only the
        // outer clip to pixels to prevent repeated fractional edge darkening.
        const auto state=clip;
        clip=bounds(12*sx,86*sy,516*sx,206*sy);
        box({9,83,510,126},t.body);
        box({12,83,504,126},t.screen);
        line(12,146,516,146,0x5b5b5b,1.6);
        const double hz=c.hz(r.lastBpm.load(),r.lastBar.load());
        XY last{};bool connected=false;
        auto finish=[&](){connected=false;};
        auto vertex=[&](double x,int value){
            XY p{12.+504.*x,199.-106.*value/Scope::maximum};
            if(connected)line(last.x,last.y,p.x,p.y,warm(),3.,true);
            last=p;connected=true;
        };
        auto band=[&](double left,double right,int low,int high){
            finish();
            if(right>left)box({12.+504.*left,197.5-106.*high/255.,
                               504.*(right-left),3.+106.*(high-low)/255.},warm());
        };
        if(tracing(r))r.scope.trace(uint64_t(r.clock.now()*1000),Scope::seconds,true,vertex,band);
        else if(Scope::dense(c,hz)){
            const int code=Scope::envelope(c);
            if(code&Scope::bandFlag)band(0.,1.,(code>>8)&255,code&255);
            else{vertex(0.,code);vertex(1.,code);}
        }else display::preview(c,hz,vertex);
        finish();
        clip=state;
    }
    void mapState(bool confirm,Wave wave){
        box(mapBounds,t.screen);
        label(L"Waveform",20,221,t.caption,-1,88);
        if(confirm){
            box(Rect{19,236,107,26},t.accent);label(L"Clear All",72,249,t.ink,0,102);
        }else{
            label(ascii(waves[unsigned(wave)]),20,249,warm(),-1,81);tri(112,244,14,10,warm());
        }
    }
    void modeControl(const Config& c){
        if(hasSeed(c.wave)){
            label(L"Seed",295,67,t.caption,-1,40);
            label(std::to_wstring(c.seed),341,67,warm(),-1,59);
            arc(415,67,8,.33,5.55,warm(),2.3);tri(421,57,9,8,warm());
            box(rect(repeatBox),c.repeat?(enabled?t.accent:t.off):t.outline);
            label(L"Repeat",471,67,c.repeat?t.ink:t.caption,0,70);
        }else if(c.wave!=Wave::Sine){
            const bool square=c.wave==Wave::Square;
            label(square?L"Pulse Width":L"Skew",305,67,t.caption,-1,120);
            label(shown(square?PulseWidth:Skew,c),505,67,cold(),1,78);
        }
    }
    void syncMode(const Config& c){
        const auto beat=buttons[SyncButton];
        button(buttons[HzButton],L"Hz",!c.sync);
        button(beat,L"",c.sync);
        const Color ink=c.sync?t.ink:enabled?t.text:t.off;
        // Metronome, with an angled pendulum instead of the word "Sync".
        line(145,320,141,333,ink,2.2,true);line(141,333,156,333,ink,2.2,true);
        line(156,333,154,326,ink,2.2,true);line(148,328,153,317,ink,2.4,true);
        line(105,311,119,311,t.divider,1.5);
        box(Rect{129,350,18,18},t.edge);
        box(Rect{131,352,14,14},c.fast?(enabled?t.accent:t.off):t.field);
        label(L"×10",151,359,c.sync?t.off:t.text,-1,38);
    }
    void phase(const Runtime& r,const Config& c){
        label(L"Phase",452,291,t.text,0,86);
        const auto field=rect(display::phaseField);
        box(field,t.edge);box(inset(field,2,2),t.field);
        // The triangle marks an edited phase. Its size does not encode
        // phase or fill the number box. The numeric readout stays legible.
        label(shown(Phase,c),447,317,t.text,0,57);
        triangle({493,308},{477,317},{493,326},c.phase>0.&&enabled?t.cyan:t.body);
        button(buttons[HoldButton],L"Hold",c.hold);
        const bool active=enabled&&(!c.sync||!c.evolving)&&!(c.repeat&&r.playing.load());
        const bool retrigger=active&&pressed==Retrigger;
        dot(482,349,13,t.edge);dot(482,349,11,retrigger?t.accent:t.field);
        label(L"R",482,349,retrigger?t.ink:active?t.text:t.off,0,18);
    }
    void rangeField(int index,double value){
        // Left-align both values after the measured label. Keep the gap to
        // the unit constant even for narrow digits and fractional values.
        const double left=display::dials[index].x+4;
        std::wstring caption=index==6?L"Min":L"Max";
        const double titleWidth=std::min(index==6?33.:38.,measure(caption));
        const double numberX=left+titleWidth+6;
        const double scaled=100.*value;
        std::wstring digits=format(std::abs(scaled-std::round(scaled))<.05?L"%.0f":L"%.1f",scaled);
        const double numberWidth=std::min(36.,measure(digits));
        label(caption,left,67,t.caption,-1,titleWidth);
        label(digits,numberX,67,cold(),-1,numberWidth);
        label(L"%",numberX+numberWidth+4,67,cold(),-1,18);
    }
    void full(const Runtime& r,const Values& v,const Config& c,bool pending){
        title(r,c);
        rounded({12,46,504,222},t.screen);
        const bool running=r.requested.load();
        const auto run=rect(buttons[RunButton]);
        const auto color=enabled&&r.enabled.load()?warm():t.off;
        box(run,color);if(!running)box(inset(run,2,2),t.screen);
        label(running?L"Stop":L"Run",48.5,67,running?t.ink:color,0,51);
        rangeField(6,c.lo);rangeField(7,c.hi);
        modeControl(c);waveform(r,c);
        mapState(pending,c.wave);
        for(int i:{8,9,4,5}){
            const Id p=display::controls[i];
            const int x=display::dials[i].x+7;
            const bool available=display::editable(p,c.wave);
            label(ascii(specs[p].name),x,221,t.caption,-1,i==8?52:i==9?48:86);
            label(shown(p,c),x,249,available?warm():t.caption,-1,85);
        }
        for(int i=0;i<3;i++)knob(i,v,c);
        syncMode(c);phase(r,c);
        gesture(c);
    }
};
}
