// Original fixed panel coordinates are small integers and fit a GDI+ float exactly.
#pragma warning(push)
#pragma warning(disable:4244)
#include "WinWidgets.hpp"
#pragma warning(pop)
#include <windowsx.h>
#include <new>

// Give the shared panel a stable C++ type name. MSVC otherwise includes a
// per-source-path value in its shared_ptr metadata. The only DLL export is the factory.
namespace sml::win {
constexpr UINT_PTR uiTimer=1,panelSubclass=0x5391;
// One ordinary message timer per open editor. Do not alter global Windows
// timer resolution or schedule work in the audio callback.
double dpiFactor(HWND parent)noexcept{
    using GetWindowDpi=UINT(WINAPI*)(HWND);
    static const GetWindowDpi query=[](){
        auto lib=GetModuleHandleW(L"user32.dll");
        auto proc=lib?GetProcAddress(lib,"GetDpiForWindow"):nullptr;
        GetWindowDpi get=nullptr;
        static_assert(sizeof(get)==sizeof(proc));
        std::memcpy(&get,&proc,sizeof get);
        return get;
    }();
    UINT dpi=query?query(parent):0;
    if(!dpi){
        if(auto dc=GetDC(parent)){
            int px=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(parent,dc);
            if(px>0)dpi=UINT(px);
        }
    }
    return std::clamp(dpi,96u,288u)/96.;
}
struct GraphicsSession {
    ULONG_PTR token=0;
    GraphicsSession(){
        Gdiplus::GdiplusStartupInput settings;
        if(Gdiplus::GdiplusStartup(&token,&settings,nullptr)!=Gdiplus::Ok)token=0;
    }
    ~GraphicsSession(){if(token)Gdiplus::GdiplusShutdown(token);}
};
struct Panel : Logic, std::enable_shared_from_this<Panel> {
    GraphicsSession session;
    std::unique_ptr<TextKit> fonts;
    std::unique_ptr<Gdiplus::Bitmap> surface;
    HWND window=nullptr;
    ResizeLink resize;
    int pixelWidth=width,pixelHeight=height,gripWidth=0;
    UINT period=0;
    void (*scaleChanged)(void*)=nullptr;
    bool cadence(bool moving,bool visible=true){
        const UINT next=UINT(paintInterval(moving,visible,pixelWidth));
        if(period==next)return true;
        if(!window||!SetTimer(window,uiTimer,next,nullptr))return false;
        period=next;return true;
    }
    POINT gripStart{};
    int xAt(int px)const{return int(std::floor(double(px)*width/pixelWidth));}
    int yAt(int py)const{return int(std::floor(double(py)*height/pixelHeight));}
    void invalidate(int left,int top,int right,int bottom)const{
        RECT bounds{LONG(left*pixelWidth/width),LONG(top*pixelHeight/height),
                    LONG((right*pixelWidth+width-1)/width),LONG((bottom*pixelHeight+height-1)/height)};
        InvalidateRect(window,&bounds,FALSE);
    }
    bool attached=false;
    std::wstring lastText;
    double lastMotion=0;
    bool lastRepeatPlaying=false,lastLive=false,lastRun=false,lastPending=false,lastEnabled=true;
    double lastTraceAt=-1.;
    int lastValue=-1,lastLane=-2;
    double lastSpan=0;
    uint32_t revision=0;
    Values lastKnobs{};
    explicit Panel(Runtime* r,int w=width,int h=height):pixelWidth(w),pixelHeight(h){
        bind(r);
        if(session.token)surface=std::make_unique<Gdiplus::Bitmap>(w,h,PixelFormat32bppPARGB);
        if(session.token)fonts=std::make_unique<TextKit>();
    }
    static double seconds()noexcept{return GetTickCount64()*.001;}
    // The inline EDIT is owned by this panel. All window messages for text
    // editing target this child only. No global keyboard or mouse hooks.
    HWND field=nullptr;
    HFONT fieldFont=nullptr;
    HBRUSH fieldFill=nullptr;
    bool typing=false,invalid=false;
    unsigned seedRevision=0;
    Wave seedWave=Wave::Random;
    double seedOrigin=0.;
    static constexpr COLORREF fieldBG=RGB(22,24,31);
    ~Panel(){
        if(fieldFont)DeleteObject(fieldFont);
        if(fieldFill)DeleteObject(fieldFill);
    }
    bool currentSeed()const noexcept{
        return runtime&&seedRevision==runtime->revision.load()&&seedWave==runtime->knobs.active()&&
            seedOrigin==runtime->knobs.get(Seed);
    }
    int seedText()const noexcept{
        if(!typing||!field)return -1;
        wchar_t text[128]{};
        if(GetWindowTextLengthW(field)>=int(std::size(text)))return -1;
        const int n=GetWindowTextW(field,text,int(std::size(text)));
        return seedNumber(std::wstring_view(text,n));
    }
    COLORREF fieldFG()const noexcept{return invalid?RGB(255,103,87):RGB(255,194,74);}
    void finishSeed(int number){
        if(!typing)return;
        typing=invalid=false;
        if(field)ShowWindow(field,SW_HIDE);
        if(number>=0&&number<=specs[Seed].n&&currentSeed()){
            const double value=fromPlain(Seed,number);
            if(value!=seedOrigin)runtime->edit(Seed,value);
        }
    }
    void seedKey(WPARAM key){
        if(!typing||!field)return;
        int number=key==VK_ESCAPE?-1:seedText();
        if(key!=VK_ESCAPE&&number<0&&currentSeed()){
            invalid=true;
            Edit_SetSel(field,0,-1);
            RedrawWindow(field,nullptr,nullptr,RDW_FRAME|RDW_INVALIDATE);
            report("Use a whole number from 0 to 65535.");return;
        }
        finishSeed(number);
        if(attached&&window){SetFocus(window);update();}
    }
    int rim()const noexcept{return std::max(1,MulDiv(1,pixelWidth,width));}
    static LRESULT CALLBACK fieldEvents(HWND hwnd,UINT msg,WPARAM key,LPARAM l,UINT_PTR id,DWORD_PTR data){
        auto& p=*reinterpret_cast<Panel*>(data);
        auto keep=p.weak_from_this().lock();
        try{
            switch(msg){
            case WM_GETDLGCODE:return DLGC_WANTALLKEYS|DLGC_WANTCHARS|DLGC_HASSETSEL;
            case WM_KEYDOWN:
                if(key==VK_ESCAPE||key==VK_RETURN||key==VK_TAB){p.seedKey(key);return 0;}
                if(key=='A'&&(GetKeyState(VK_CONTROL)&0x8000)){Edit_SetSel(hwnd,0,-1);return 0;}
                break;
            case WM_CHAR:
                if(key==VK_ESCAPE||key==VK_RETURN||key==VK_TAB||key==1)return 0;
                break;
            case WM_NCCALCSIZE:{
                RECT* bounds=key?&reinterpret_cast<NCCALCSIZE_PARAMS*>(l)->rgrc[0]:reinterpret_cast<RECT*>(l);
                const int rim=p.rim();
                if(bounds->right-bounds->left>2*rim&&bounds->bottom-bounds->top>2*rim)
                    InflateRect(bounds,-rim,-rim);
                return 0;
            }
            case WM_NCPAINT:{
                if(HDC dc=GetWindowDC(hwnd)){
                    RECT r{};GetWindowRect(hwnd,&r);OffsetRect(&r,-r.left,-r.top);
                    SetDCBrushColor(dc,p.fieldFG());
                    for(int i=p.rim();i>0;--i){
                        FrameRect(dc,&r,HBRUSH(GetStockObject(DC_BRUSH)));
                        InflateRect(&r,-1,-1);
                    }
                    ReleaseDC(hwnd,dc);
                }
                return 0;
            }
            case WM_NCDESTROY:
                p.field=nullptr;p.typing=p.invalid=false;
                RemoveWindowSubclass(hwnd,fieldEvents,id);break;
            }
        }catch(...){return 0;}
        return DefSubclassProc(hwnd,msg,key,l);
    }
    void layoutSeed(){
        if(!field)return;
        auto sx=[&](int x){return MulDiv(x,pixelWidth,width);};
        auto sy=[&](int y){return MulDiv(y,pixelHeight,height);};
        const int h=sy(21);
        HFONT font=CreateFontW(std::max(8,h-2*rim()),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        if(font){
            SendMessageW(field,WM_SETFONT,WPARAM(font),FALSE);
            if(fieldFont)DeleteObject(fieldFont);
            fieldFont=font;
        }
        SetWindowPos(field,HWND_TOP,sx(19),sy(213),sx(62),h,SWP_NOACTIVATE|SWP_FRAMECHANGED);
        SendMessageW(field,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(sx(2),sx(1)));
    }
    void beginSeed(){
        if(!runtime||!attached||!window||typing||!hasSeed(runtime->knobs.active()))return;
        if(!fieldFill)fieldFill=CreateSolidBrush(fieldBG);
        if(!fieldFill)return;
        if(!field){
            field=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|ES_LEFT|ES_AUTOHSCROLL,
                0,0,1,1,window,nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!field)return;
            if(!SetWindowSubclass(field,fieldEvents,1,reinterpret_cast<DWORD_PTR>(this))){
                DestroyWindow(field);field=nullptr;return;
            }
        }
        seedRevision=runtime->revision.load();seedWave=runtime->knobs.active();
        seedOrigin=runtime->knobs.get(Seed);
        layoutSeed();
        SetWindowTextW(field,std::to_wstring(int(plain(Seed,seedOrigin))).c_str());
        invalid=false;typing=true;
        ShowWindow(field,SW_SHOWNOACTIVATE);
        SetFocus(field);
        if(!field||GetFocus()!=field){finishSeed(-1);return;}
        Edit_SetSel(field,0,-1);
        report("Seed 0-65535. Enter to apply, Esc to cancel.");
    }
    void focusPanel(int x,int y,bool right){
        if(typing)finishSeed(!right&&seedArrow.contains(x,y)?-1:seedText());
        if(window&&attached&&GetFocus()!=window)SetFocus(window);
    }
    void endGesture(){
        gripWidth=0;Logic::endGesture();
        if(window&&GetCapture()==window)ReleaseCapture();
    }
    int menu(Popup& list,int x,int y){
        if(!window||!attached||!list.handle||!IsWindowVisible(window))return -1;
        POINT pt{MulDiv(x,pixelWidth,width),MulDiv(y,pixelHeight,height)};
        if(!ClientToScreen(window,&pt))return -1;
        // The host can close the panel while TrackPopupMenu runs its message loop.
        return TrackPopupMenu(list.handle,TPM_RETURNCMD|TPM_NONOTIFY|TPM_LEFTALIGN|TPM_RIGHTBUTTON,
                              pt.x,pt.y,0,window,nullptr)-1;
    }
    void times(int y){
        if(!runtime||!window)return;
        const unsigned stamp=runtime->revision.load();
        const Config c(runtime->knobs.snapshot());
        const Id id=c.sync?Division:Rate;
        Popup list;if(!list.handle)return;
        auto level=[&](int i){return c.sync?fromPlain(Division,i):rateN(display::rates[i]);};
        const int count=c.sync?divCount:display::rateCount;
        for(int i=0;i<count;i++){
            if(c.sync&&i==15)AppendMenuW(list.handle,MF_SEPARATOR,0,nullptr);
            auto text=c.sync?ascii(divisions[i].label):rateLabel(display::rates[i]*(c.fast?10.:1.));
            list.add(i+1,text,std::abs(runtime->knobs.get(id)-level(i))<1./65536.);
        }
        const int choice=menu(list,16,y);
        if(runtime&&stamp==runtime->revision.load()&&choice>=0&&choice<count&&
           c.sync==(runtime->knobs.get(Sync)>.5))runtime->edit(id,level(choice));
    }
    void selectMode(Menu which,int row,unsigned stamp){
        if(!runtime||stamp!=runtime->revision.load()||row<0)return;
        cancel();
        if(which==Menu::Waveform&&row<int(waveCount)){
            if(Wave(row)!=runtime->knobs.active())runtime->edit(Waveform,fromPlain(Waveform,row));
        }else if(which==Menu::Alignment&&row<4&&runtime->knobs.active()==Wave::Sine)
            runtime->edit(Phase,.25*row);
    }
    void modes(Menu which){
        if(!runtime||!window||!attached||!IsWindowVisible(window))return;
        const unsigned stamp=runtime->revision.load();
        Popup list;if(!list.handle)return;
        list.modes(*runtime,which,dpiFactor(window));
        const int row=menu(list,16,which==Menu::Waveform?73:236);
        selectMode(which,row,stamp);
    }
    void clicked(int key,bool right=false){Logic::clicked(key,right);}
    void down(int x,int y,bool twice,bool right=false){
        endGesture();
        if(Logic::down(x,y,twice,right)){times(y+(right?0:5));return;}
        if(window&&(button>=0||drag>=0))SetCapture(window);
    }
    void up(int x,int y,bool right){
        const Menu result=Logic::up(x,y,right);
        endGesture();
        if(result==Menu::SeedInput)beginSeed();
        else if(result!=Menu::None)modes(result);
    }
    void wheel(POINT pt,int amount,bool shift){
        if(!window||!ScreenToClient(window,&pt))return;
        Logic::wheel(xAt(pt.x),yAt(pt.y),amount,shift);
    }
    std::wstring status(const Config& c)const{
        if(!c.sync)return rateLabel(c.rate);
        wchar_t buf[48]={};
        const double bpm=runtime->lastBpm.load();
        const int precision=std::abs(bpm-std::round(bpm))<.0005?0:3;
        std::swprintf(buf,48,L"%.*f",precision,bpm);
        std::wstring tempo=buf;
        if(precision)while(tempo.size()&&tempo.back()==L'0')tempo.pop_back();
        if(!tempo.empty()&&tempo.back()==L'.')tempo.pop_back();
        return tempo+L" BPM  ·  "+ascii(divisions[c.division].label);
    }
    void update(bool force=false){
        if(!attached||!window||!runtime)return;
        auto& r=*runtime;
        if(checkRevision()){endGesture();force=true;}
        if(typing&&!currentSeed())finishSeed(-1);
        auto values=r.knobs.snapshot();Config c(values,r.evolving.load());
        bool live=tracing(r),run=r.requested,enabled=r.enabled.load();
        const bool repeatPlaying=c.repeat&&r.playing.load();
        double now=seconds(),span=Scope::span(c.hz(r.lastBpm,r.lastBar),c.wave);
        auto text=status(c);
        int v=live?r.displayValue.load():-1,lane=r.lane.load();
        const uint32_t rev=r.scope.changes.load();
        bool full=force||lastRepeatPlaying!=repeatPlaying||text!=lastText||live!=lastLive||lastKnobs!=values||
                  lastRun!=run||lastSpan!=span||lastLane!=lane||lastEnabled!=enabled;
        bool newMap=lastPending!=pendingClear;
        bool newValue=v!=lastValue;
        const double clockAt=r.clock.now();
        if(rev!=revision||live!=lastLive)lastMotion=now;
        const bool moving=live&&(rev!=revision||now-lastMotion<=span+.05);
        const bool trace=(live&&newValue)||(moving&&(rev!=revision||clockAt!=lastTraceAt));
        cadence(moving||drag>=0);
        if(!full&&!newMap&&!newValue&&!trace)return;
        Canvas paint(surface.get(),fonts.get());
        if(full){
            paint.full(r,values,c,text,false,pendingClear);
            InvalidateRect(window,nullptr,FALSE);
        }else{
            if(newMap){
                paint.mapState(pendingClear,c.wave);
                invalidate(13,42,121,74);
            }
            if(trace){
                paint.waveform(r,c,v);
                invalidate(8,76,472,184);
            }
            if(newValue){
                paint.value(v);
                invalidate(390,45,464,73);
            }
        }
        if(full||newValue)lastValue=v;
        if(full||trace)lastTraceAt=clockAt;
        lastRepeatPlaying=repeatPlaying;lastEnabled=enabled;
        lastText=text;lastRun=run;lastPending=pendingClear;lastLive=live;
        lastKnobs=values;revision=rev;lastSpan=span;lastLane=lane;
    }
    void close(){
        if(runtime&&runtime->editor==window)runtime->editor=nullptr;
        attached=false;bind(nullptr);resize={};scaleChanged=nullptr;
        finishSeed(-1);endGesture();
        if(window&&period)KillTimer(window,uiTimer);
        period=0;
    }
};

LRESULT CALLBACK events(HWND hwnd,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
    auto& p=*reinterpret_cast<Panel*>(data);
    auto keep=p.weak_from_this().lock();
    const int x=p.xAt(GET_X_LPARAM(l)),y=p.yAt(GET_Y_LPARAM(l));
    try{
    switch(msg){
    case WM_CTLCOLOREDIT:
        if(p.field&&reinterpret_cast<HWND>(l)==p.field){
            auto dc=reinterpret_cast<HDC>(w);
            SetTextColor(dc,p.fieldFG());SetBkColor(dc,Panel::fieldBG);
            return reinterpret_cast<LRESULT>(p.fieldFill);
        }
        break;
    case WM_COMMAND:
        if(p.field&&reinterpret_cast<HWND>(l)==p.field){
            if(HIWORD(w)==EN_CHANGE&&p.invalid){
                p.invalid=false;RedrawWindow(p.field,nullptr,nullptr,RDW_FRAME|RDW_INVALIDATE);
            }else if(HIWORD(w)==EN_KILLFOCUS&&p.typing){
                const HWND next=GetFocus();
                p.finishSeed(next&&GetAncestor(next,GA_ROOT)==GetAncestor(hwnd,GA_ROOT)?p.seedText():-1);
                p.update();
            }
            return 0;
        }
        break;
    case WM_GETDLGCODE:
        if(p.pendingClear&&w==VK_ESCAPE)return DLGC_WANTMESSAGE;
        break;
    case WM_KEYDOWN:
        if(w==VK_ESCAPE&&p.pendingClear){p.pendingClear=false;p.endGesture();p.update();return 0;}
        break;
    case WM_SETCURSOR:{
        DWORD pos=GetMessagePos();
        POINT pt{GET_X_LPARAM(pos),GET_Y_LPARAM(pos)};
        if(p.gripWidth||(ScreenToClient(hwnd,&pt)&&zoom::corner(p.xAt(pt.x),p.yAt(pt.y)))){
            SetCursor(LoadCursorW(nullptr,IDC_SIZENWSE));return TRUE;
        }
        break;
    }
    case WM_ERASEBKGND:return TRUE;
    case WM_PRINTCLIENT:
    case WM_PAINT:{
        PAINTSTRUCT state={};
        HDC dc=msg==WM_PAINT?BeginPaint(hwnd,&state):reinterpret_cast<HDC>(w);
        if(dc&&p.surface){
            Gdiplus::Graphics g(dc);
            RECT rc=msg==WM_PAINT?state.rcPaint:RECT{0,0,p.pixelWidth,p.pixelHeight};
            int len=rc.right-rc.left,h=rc.bottom-rc.top;
            if(len>0&&h>0)g.DrawImage(p.surface.get(),Gdiplus::Rect(rc.left,rc.top,len,h),
                                      rc.left,rc.top,len,h,Gdiplus::UnitPixel);
        }
        if(msg==WM_PAINT)EndPaint(hwnd,&state);
        return 0;
    }
    case WM_TIMER:
        if(w==uiTimer&&p.attached){
            if(IsWindowVisible(hwnd))p.update();
            else p.cadence(false,false);
        }
        return 0;
#ifdef WM_DPICHANGED_AFTERPARENT
    case WM_DPICHANGED_AFTERPARENT:
        if(p.attached&&p.scaleChanged)p.scaleChanged(p.resize.token);
        break;
#endif
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        p.focusPanel(x,y,false);
        if(p.resize.request&&zoom::corner(x,y)){
            p.pendingClear=false;p.endGesture();p.update();
            if(msg==WM_LBUTTONDBLCLK){p.resize.reset();return 0;}
            p.gripStart={GET_X_LPARAM(l),GET_Y_LPARAM(l)};
            ClientToScreen(hwnd,&p.gripStart);
            p.gripWidth=p.pixelWidth;
            SetCapture(hwnd);return 0;
        }
        p.down(x,y,msg==WM_LBUTTONDBLCLK);p.update();return 0;
    case WM_LBUTTONUP:
        p.up(x,y,false);p.update();return 0;
    case WM_MOUSEMOVE:
        if(p.gripWidth){
            POINT pt{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ClientToScreen(hwnd,&pt);
            p.resize.send(zoom::drag(p.gripWidth,pt.x-p.gripStart.x,pt.y-p.gripStart.y));return 0;
        }
        if(p.drag>=0){p.move(y,(w&MK_SHIFT)!=0);p.update();}return 0;
    case WM_MOUSEWHEEL:
        // Wheel lParam is in screen pixels, unlike the other mouse messages.
        p.wheel({GET_X_LPARAM(l),GET_Y_LPARAM(l)},GET_WHEEL_DELTA_WPARAM(w),(w&MK_SHIFT)!=0);
        p.update();return 0;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONDBLCLK:
        p.focusPanel(x,y,true);
        p.down(x,y,msg==WM_RBUTTONDBLCLK,true);p.update();return 0;
    case WM_RBUTTONUP:
        p.up(x,y,true);p.update();return 0;
    case WM_CAPTURECHANGED:
        if(p.button>=0)p.pendingClear=false;
        p.endGesture();return 0;
    case WM_SHOWWINDOW:
        if(!w){p.finishSeed(-1);p.pendingClear=false;p.endGesture();if(p.attached)p.cadence(false,false);}
        else p.update();
        break;
    case WM_KILLFOCUS:
        if(p.field&&reinterpret_cast<HWND>(w)==p.field)break;
        p.pendingClear=false;p.endGesture();p.update();break;
    case WM_CANCELMODE:
        p.finishSeed(-1);
        p.pendingClear=false;p.endGesture();p.update();break;
    case WM_DESTROY:p.close();break;
    case WM_NCDESTROY:
        p.close();p.window=nullptr;
        RemoveWindowSubclass(hwnd,events,id);break;
    }
    }catch(...){
        p.pendingClear=false;p.endGesture();return 0;
    }
    return DefSubclassProc(hwnd,msg,w,l);
}
struct Editor final:Runtime {
    using Runtime::Runtime;
    std::shared_ptr<Panel> panel;
    double factor=1.;
    int logicalWidth=zoom::normal;
    ~Editor()override{display(nullptr);}
    static void rescale(void* token)noexcept{
        auto& e=*static_cast<Editor*>(token);
        if(!e.panel||!e.panel->window)return;
        auto newScale=dpiFactor(GetParent(e.panel->window));
        if(newScale==e.factor)return;
        resizeTo(e,zoom::scaled(e.logicalWidth,newScale),newScale);
    }
    static void request(void* token,int px)noexcept{
        auto& e=*static_cast<Editor*>(token);
        resizeTo(e,px,e.factor);
    }
    static void resizeTo(Editor& e,int px,double scale)noexcept{
        if(!e.editor||!e.panel||!e.panel->window)return;
        try{
            const auto keep=e.panel;
            auto& p=*keep;
            int w=px?zoom::limit(px,scale):zoom::scaled(zoom::normal,scale);
            int h=zoom::proportional(w);
            if(p.pixelWidth==w&&p.pixelHeight==h){
                e.factor=scale;e.logicalWidth=int(std::lround(w/scale));return;
            }
            auto bitmap=std::make_unique<Gdiplus::Bitmap>(w,h,PixelFormat32bppPARGB);
            if(bitmap->GetLastStatus()!=Gdiplus::Ok)return;
            if(!SetWindowPos(e.editor,nullptr,0,0,w,h,SWP_NOMOVE|SWP_NOACTIVATE|SWP_NOZORDER))return;
            if(!p.attached||p.runtime!=&e)return;
            p.pixelWidth=w;p.pixelHeight=h;p.surface=std::move(bitmap);
            e.factor=scale;e.logicalWidth=int(std::lround(w/scale));
            if(p.typing)p.layoutSeed();
            p.update(true);e.notify(fl::Resized);
        }catch(...){}
    }
    void display(HWND parent)override{
        if(panel&&panel->window){panel->close();DestroyWindow(panel->window);}
        editor=nullptr;panel.reset();
        if(!parent||!IsWindow(parent))return;
        try{
            factor=dpiFactor(parent);
            int w=zoom::scaled(logicalWidth,factor),h=zoom::proportional(w);
            auto p=std::make_shared<Panel>(this,w,h);
            if(!p->session.token)return;
            if(!p->surface||p->surface->GetLastStatus()!=Gdiplus::Ok)return;
            HWND child=CreateWindowExW(0,L"STATIC",L"RAND Tool",WS_CHILD|WS_CLIPSIBLINGS|WS_CLIPCHILDREN|SS_NOTIFY,
                                      0,0,w,h,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!child)return;
            p->window=child;p->resize={this,request};p->scaleChanged=rescale;
            if(!SetWindowSubclass(child,events,panelSubclass,reinterpret_cast<DWORD_PTR>(p.get()))||
               !p->cadence(false)){DestroyWindow(child);return;}
            p->attached=true;panel=std::move(p);editor=child;
            panel->update(true);ShowWindow(editor,SW_SHOWNOACTIVATE);
        }catch(...){
            if(panel&&panel->window){panel->close();DestroyWindow(panel->window);}
            editor=nullptr;panel.reset();
        }
    }
};
}
#ifndef RAND_TEST
extern "C" __declspec(dllexport) fl::Effect* CreatePlugInstance(fl::Host* h,fl::Word tag) noexcept {
    try {return h?new sml::win::Editor(h,tag):nullptr;}
    catch(...){return nullptr;}
}
#endif
