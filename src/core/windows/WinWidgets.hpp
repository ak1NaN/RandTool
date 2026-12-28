#pragma once
#include "WinDraw.hpp"
#include <string_view>
namespace sml::win {
// Same rules as the macOS inline editor. Never coerce bad text to a new seed.
inline int seedNumber(std::wstring_view text)noexcept{
    constexpr auto blank=L" \t\r\n\f\v\u00a0\u1680\u2000\u2001\u2002\u2003\u2004\u2005\u2006\u2007\u2008\u2009\u200a\u2028\u2029\u202f\u205f\u3000";
    const auto first=text.find_first_not_of(blank);
    if(first==text.npos)return -1;
    text=text.substr(first,text.find_last_not_of(blank)-first+1);
    if(text.size()>5)return -1;
    int result=0;
    for(int c:text){
        if(c>=0xff10&&c<=0xff19)c+=L'0'-0xff10;
        if(c<L'0'||c>L'9')return -1;
        result=10*result+c-L'0';
    }
    return result>specs[Seed].n?-1:result;
}

// A short-lived native popup. Only the waveform picker needs bitmaps.
// Icons are 32-bit premultiplied DIBs in the current system menu text color.
struct Popup {
    HMENU handle=CreatePopupMenu();
    std::array<HBITMAP,waveCount> icons{};
    Popup()=default;
    Popup(const Popup&)=delete;
    Popup& operator=(const Popup&)=delete;
    ~Popup(){
        if(handle)DestroyMenu(handle);
        for(auto icon:icons)if(icon)DeleteObject(icon);
    }
    void add(int id,const std::wstring& name,bool current){
        AppendMenuW(handle,MF_STRING|(current?MF_CHECKED:0),UINT_PTR(id),name.c_str());
    }
    void icon(unsigned index,double factor){
        if(!handle||index>=icons.size()||icons[index])return;
        const int w=zoom::scaled(28,factor),h=zoom::scaled(16,factor);
        BITMAPINFO bi{};
        auto& info=bi.bmiHeader;
        info.biSize=sizeof(info);info.biWidth=w;info.biHeight=-h;
        info.biPlanes=1;info.biBitCount=32;info.biCompression=BI_RGB;
        void* buffer=nullptr;
        auto& image=icons[index];
        image=CreateDIBSection(nullptr,&bi,DIB_RGB_COLORS,&buffer,nullptr,0);
        if(!image||!buffer)return;
        {
            using namespace Gdiplus;
            Bitmap pixels(w,h,w*4,PixelFormat32bppPARGB,static_cast<BYTE*>(buffer));
            Graphics g(&pixels);
            g.Clear(Color(0,0,0,0));g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.ScaleTransform(w/28.f,h/16.f);
            const COLORREF fg=GetSysColor(COLOR_MENUTEXT);
            Pen pen(Color(GetRValue(fg),GetGValue(fg),GetBValue(fg)),1.45f);
            pen.SetLineJoin(LineJoinRound);
            Config c(Values{});c.wave=Wave(index);c.seed=13;c.skew=0.;c.pulse=.5;
            PointF pts[209];int n=0;
            for(int i=0;i<=104;i++){
                const double t=double(i)/104.,cy=t*(hasSeed(c.wave)?5.99:1.999);
                const float x=float(1.+26.*t);
                const float y=float(13.-10.*waveformValue(c,int64_t(cy),cy-std::floor(cy)));
                if(n&&hardEdges(c.wave)&&y!=pts[n-1].Y){const float old=pts[n-1].Y;pts[n++]={x,old};}
                pts[n++]={x,y};
            }
            g.DrawLines(&pen,pts,n);
        }
        MENUITEMINFOW item{};item.cbSize=sizeof(item);
        item.fMask=MIIM_BITMAP;item.hbmpItem=image;
        SetMenuItemInfoW(handle,index+1,FALSE,&item);
    }
    void modes(const Runtime& r,Menu which,double factor){
        if(which==Menu::Waveform){
            const Wave active=r.knobs.active();
            for(unsigned i=0;i<waveCount;++i){
                add(int(i)+1,ascii(waves[i]),Wave(i)==active);
                icon(i,factor);
            }
        }else if(which==Menu::Alignment&&r.knobs.active()==Wave::Sine){
            const int at=phaseChoice(r.knobs.get(Phase));
            for(int i=0;i<4;++i)add(i+1,ascii(phases[i])+L"   "+std::to_wstring(i*90)+L"°",i==at);
        }
    }
};
}
