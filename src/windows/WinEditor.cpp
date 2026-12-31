#include "Menus.hpp"
#include <windowsx.h>
#include <new>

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

int scaled(double x,double scale)noexcept{return int(std::lround(x*scale));}
struct Panel final: Logic, std::enable_shared_from_this<Panel> {
    std::unique_ptr<Surface> surface;
    HWND window=nullptr;
    ZoomLink zoomLink{};
    int pixelWidth,pixelHeight,percent;
    double dpi;
    UINT period=0;
    void (*scaleChanged)(void*)=nullptr;
    bool attached=false,dialogOpen=false;
    Theme theme=Theme::Dark;
    Path recent;
    Preset saved{};
    uint32_t savedRevision=0;
    double lastMotion=0,lastTrace=-1.,lastBpm=0.,lastBar=0.;
    bool lastRepeatPlaying=false,lastLive=false,lastRun=false,lastPending=false,lastEnabled=true;
    int lastLane=-2,lastFocus=-1,lastPress=-1;
    uint32_t scopeRevision=0;
    Values lastKnobs{};
    Panel(Runtime* r,int w,int h,int zoom,double scale):surface(std::make_unique<Surface>(w,h)),
        pixelWidth(w),pixelHeight(h),percent(zoom),dpi(scale){
        bind(r);theme=settings().theme.load();
    }
    static double seconds()noexcept{return GetTickCount64()*.001;}
    bool cadence(bool moving,bool visible=true){
        const UINT next=UINT(paintInterval(moving,visible));
        if(period==next)return true;
        if(!window||!SetTimer(window,uiTimer,next,nullptr))return false;
        period=next;return true;
    }
    int xAt(int px)const{return int(std::floor(double(px)*width/pixelWidth));}
    int yAt(int py)const{return int(std::floor(double(py)*height/pixelHeight));}
    void invalidate(Rect box)const{
        RECT bounds{LONG(std::floor(box.x*pixelWidth/width)),LONG(std::floor(box.y*pixelHeight/height)),
            LONG(std::ceil((box.x+box.w)*pixelWidth/width)),LONG(std::ceil((box.y+box.h)*pixelHeight/height))};
        InvalidateRect(window,&bounds,FALSE);
    }
    // Private font for the Windows edit control. Static labels use the same
    // embedded face outlines. No system font installation takes place.
    HANDLE privateFace=nullptr;
    void loadFace(){
        if(privateFace)return;
        static const int marker=0;
        HMODULE module=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(&marker),&module))return;
        HRSRC resource=FindResourceW(module,MAKEINTRESOURCEW(101),RT_RCDATA);
        if(!resource)return;
        DWORD size=SizeofResource(module,resource),count=0;
        HGLOBAL loaded=LoadResource(module,resource);
        if(void* data=loaded?LockResource(loaded):nullptr)
            privateFace=AddFontMemResourceEx(data,size,nullptr,&count);
    }
    // The inline EDIT is owned by this panel. All window messages for text
    // editing target this child only. No global keyboard or mouse hooks.
    HWND field=nullptr;
    HFONT fieldFont=nullptr;
    HBRUSH fieldFill=nullptr;
    bool typing=false,invalid=false;
    unsigned seedRevision=0;
    Wave seedWave=Wave::Random;
    double seedOrigin=0.;
    static constexpr COLORREF fieldBG=RGB(32,32,32);
    ~Panel(){
        if(fieldFont)DeleteObject(fieldFont);
        if(fieldFill)DeleteObject(fieldFill);
        if(privateFace)RemoveFontMemResourceEx(privateFace);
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
    COLORREF fieldFG()const noexcept{return invalid?RGB(255,103,87):nativeColor(reui::colors(theme).orange);}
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
    int insetY=1;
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
                    InflateRect(bounds,-rim,-std::max(rim,p.insetY));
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
        const int w=sx(seedEntry.x+seedEntry.w)-sx(seedEntry.x);
        const int h=sy(seedEntry.y+seedEntry.h)-sy(seedEntry.y);
        loadFace();
        // The reported height and figure widths vary by font driver.
        // Fit the actual metrics, including internal leading, before the
        // first paint. This prevents a clipped baseline at fractional DPI.
        const int availableH=h-2*rim(),availableW=w-2*rim()-sx(2);
        int lineHeight=availableH;
        if(auto dc=GetDC(field)){
            int em=std::max(7,sy(reui::textSize));
            for(;em>=4;--em){
                HFONT candidate=CreateFontW(-em,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,
                    DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,
                    DEFAULT_PITCH,privateFace?L"VOCO UI":L"Segoe UI");
                if(!candidate)break;
                auto prior=SelectObject(dc,candidate);
                TEXTMETRICW tm{};
                const bool measured=GetTextMetricsW(dc,&tm);
                LONG widest=0;
                for(wchar_t digit=L'0';digit<=L'9';++digit){
                    wchar_t digits[5]={digit,digit,digit,digit,digit};
                    SIZE size{};
                    if(GetTextExtentPoint32W(dc,digits,5,&size))widest=std::max(widest,size.cx);
                }
                SelectObject(dc,prior);
                if(em>4&&measured&&(tm.tmHeight>availableH||widest>availableW)){
                    DeleteObject(candidate);continue;
                }
                if(measured)lineHeight=tm.tmHeight;
                SendMessageW(field,WM_SETFONT,WPARAM(candidate),FALSE);
                if(fieldFont)DeleteObject(fieldFont);
                fieldFont=candidate;break;
            }
            ReleaseDC(field,dc);
        }
        insetY=std::max(rim(),(h-lineHeight)/2);
        SetWindowPos(field,HWND_TOP,sx(seedEntry.x),sy(seedEntry.y),w,h,SWP_NOACTIVATE|SWP_FRAMECHANGED);
        SendMessageW(field,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(sx(2),0));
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
        SendMessageW(field,EM_SETLIMITTEXT,127,0);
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
        Logic::endGesture();
        if(window&&GetCapture()==window)ReleaseCapture();
    }
    bool ready()const{return attached&&runtime&&window;}
    unsigned menu(Popup& list,int x,int y){
        if(!ready()||!list.handle||!IsWindowVisible(window))return 0;
        POINT pt{MulDiv(x,pixelWidth,width),MulDiv(y,pixelHeight,height)};
        if(!ClientToScreen(window,&pt))return 0;
        return unsigned(TrackPopupMenu(list.handle,TPM_RETURNCMD|TPM_NONOTIFY|TPM_LEFTALIGN|TPM_RIGHTBUTTON,
                                       pt.x,pt.y,0,window,nullptr));
    }
    Preset initialSettings()const{
        return Preset::capture(Parameters{});
    }
    void remember(const Preset& p,const Path& file){
        if(!ready())return;
        saved=p;recent=file;savedRevision=runtime->revision.load();
    }
    void importFile(const Path& path){
        if(!ready()||dialogOpen)return;
        if(extension(path,skinSuffix)){
            Theme next;
            if(!readSkin(path,next)){report("Cannot read this RE RAND Tool skin.");return;}
            settings().select(next);update();return;
        }
        Preset p;
        if(!readPreset(path,p)){report("Cannot read this RE RAND Tool preset. Settings retained.");return;}
        finishSeed(-1);endGesture();cancel();
        if(!ready()||!runtime->applyPreset(p)||!ready())return;
        remember(p,path);update(true);report("Preset loaded");
    }
    void drop(HDROP files){
        if(!files)return;
        struct Release {HDROP data;~Release(){DragFinish(data);}} release{files};
        if(DragQueryFileW(files,0xffffffff,nullptr,0)!=1)return;
        UINT count=DragQueryFileW(files,0,nullptr,0);
        if(!count||count>=32760)return;
        Path name(count+1,L'\0');
        if(DragQueryFileW(files,0,name.data(),count+1)!=count)return;
        name.resize(count);importFile(name);
    }
    void chooseFile(unsigned id){
        if(!ready()||dialogOpen)return;
        Library library;
        if(id==DefaultFolder){
            report(library.choose({})?"Default preset folder restored":"Cannot change the preset folder");
            return;
        }
        const Path dir=id==LoadSkin?Path{}:library.folder(id==ShowFolder||id==SavePreset);
        if(dir.empty()&&(id==ShowFolder||id==SavePreset)){
            report("Reconnect the drive or select Choose Preset Folder.");
            MessageBoxW(window,L"Reconnect the drive or select Choose Preset Folder… to choose a different folder.",
                        L"Preset folder unavailable",MB_OK|MB_ICONWARNING);return;
        }
        if(id==ShowFolder){
            if(INT_PTR(ShellExecuteW(window,L"open",dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
                report("Cannot open the preset folder.");
            return;
        }
        if(id!=LoadSkin&&id!=LoadPreset&&id!=ChooseFolder&&id!=SavePreset)return;
        const auto rev=runtime->revision.load();
        const Preset snapshot=id==SavePreset?Preset::capture(runtime->knobs):Preset{};
        Path path;
        HRESULT result=E_FAIL;
        {
            dialogOpen=true;
            struct Guard{bool& value;~Guard(){value=false;}} guard{dialogOpen};
            Dialog dialog;
            result=dialog.prepare(id,dir);
            if(SUCCEEDED(result)&&ready())result=dialog.show(window,path);
        }
        if(!ready()||HRESULT_FROM_WIN32(ERROR_CANCELLED)==result)return;
        if(FAILED(result)||!localPath(path)){report("Choose a local drive and try again.");return;}
        if(id==ChooseFolder){
            report(library.choose(path)?"Preset folder set":"Cannot use that preset folder.");return;
        }
        if(id==LoadSkin){importFile(path);return;}
        if(rev!=runtime->revision.load())return;
        if(id==LoadPreset){importFile(path);return;}
        if(!savePreset(path,snapshot)){report("Could not save the preset. Check the folder and file extension.");return;}
        remember(snapshot,path);report("Preset saved");
    }
    void action(unsigned id){
        if(!ready()||!id)return;
        if(id==Initialize){
            finishSeed(-1);cancel();
            if(runtime&&runtime->applyPreset(initialSettings())&&ready()){recent.clear();update(true);}
        }else if(id==LightTheme){
            settings().select(settings().theme.load()==Theme::Dark?Theme::Light:Theme::Dark);update();
        }else if(id>=ZoomBase&&id<=ZoomBase+300){
            if(zoomLink.select&&zoom::supported(int(id-ZoomBase)))zoomLink.select(zoomLink.token,int(id-ZoomBase));
        }else chooseFile(id);
    }
    void showMenu(bool quick){
        if(!ready()||dialogOpen)return;
        const auto revision=runtime->revision.load();
        Popup list;
        Library library;
        std::vector<Path> paths;
        if(quick){
            paths=library.presets();
            const auto current=Preset::capture(runtime->knobs).encode();
            list.quick(paths,current==initialSettings().encode(),
                savedRevision==revision&&saved.encode()==current?recent:Path{});
        }else list.appearance(percent,!library.configured.empty(),theme);
        const auto choice=menu(list,quick?display::open.x:display::menu.x,40);
        if(!ready()||revision!=runtime->revision.load()||!choice)return;
        if(choice>=QuickBase&&choice-QuickBase<paths.size())importFile(paths[choice-QuickBase]);
        else action(choice);
    }
    void modes(){
        if(!ready())return;
        auto revision=runtime->revision.load();
        Popup list;list.waveforms(runtime->knobs.active(),dpi);
        unsigned row=menu(list,16,266);
        if(!ready()||!row||row>waveCount||revision!=runtime->revision.load())return;
        cancel();
        if(Wave(row-1)!=runtime->knobs.active())runtime->edit(Waveform,fromPlain(Waveform,row-1));
    }
    void beginMouse(int x,int y,double py,bool twice,bool right){
        if(!ready()||dialogOpen)return;
        endGesture();focusPanel(x,y,right);
        if(!ready())return;
        bool open=display::open.contains(x,y),save=display::save.contains(x,y);
        if(open||save||display::menu.contains(x,y)||display::title.contains(x,y)){
            cancel();update();
            if(!window||!IsWindowVisible(window))return;
            if(right||display::menu.contains(x,y))showMenu(false);
            else if(open)showMenu(true);
            else if(save)action(SavePreset);
            return;
        }
        Logic::down(x,y,twice,right,-py/dpi);
        if(window&&(button>=0||drag>=0))SetCapture(window);
    }
    void finishMouse(int x,int y,bool right){
        Menu result=Logic::up(x,y,right);
        endGesture();
        if(result==Menu::SeedInput)beginSeed();
        else if(result==Menu::Waveform){update();modes();}
    }
    void wheelAt(POINT pt,int amount,bool shift){
        if(!window||!ScreenToClient(window,&pt))return;
        Logic::wheel(xAt(pt.x),yAt(pt.y),amount,shift);
    }
    void update(bool force=false){
        if(!ready())return;
        if(checkRevision()){endGesture();force=true;}
        if(typing&&!currentSeed())finishSeed(-1);
        if(!ready())return;
        const auto next=settings().theme.load();
        if(theme!=next){
            theme=next;force=true;
            if(typing)RedrawWindow(field,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME);
        }
        auto& r=*runtime;
        auto values=r.knobs.snapshot();
        if(values[Waveform]!=lastKnobs[Waveform])focus=-1;
        const bool live=tracing(r),running=r.requested.load(),enabled=r.enabled.load();
        const bool repeatPlaying=values[Repeat]>.5&&values[Sync]<.5&&hasSeed(waveAt(values[Waveform]))&&r.playing.load();
        const int lane=r.lane.load(),feedback=drag>=0?drag:focus;
        const double bpm=r.lastBpm.load(),bar=r.lastBar.load();
        const bool changed=values!=lastKnobs;
        const unsigned dials=changed?changedDials(lastKnobs,values):0;
        const bool full=force||lastFocus!=feedback||lastPress!=pressed()||lastRepeatPlaying!=repeatPlaying||
            (changed&&!dials)||lastBpm!=bpm||lastBar!=bar||lastLive!=live||lastRun!=running||
            lastEnabled!=enabled||lane!=lastLane;
        const double now=seconds(),at=r.clock.now();
        const auto rev=r.scope.changes.load();
        if(rev!=scopeRevision||live!=lastLive)lastMotion=now;
        const bool moving=live&&(rev!=scopeRevision||now-lastMotion<=Scope::seconds+.05);
        const bool trace=moving&&(rev!=scopeRevision||at!=lastTrace);
        cadence(moving||drag>=0);
        const bool map=lastPending!=pendingClear;
        if(!full&&!trace&&!map&&!dials)return;
        const Config c(values,r.evolving.load());
        Canvas cv(*surface,theme);
        cv.enabled=!c.bypassed;cv.pressed=pressed();cv.dragging=feedback;
        if(full){
            cv.full(r,values,c,pendingClear);
            InvalidateRect(window,nullptr,FALSE);
        }else{
            if(trace||(!live&&dials)){
                cv.waveform(r,c);invalidate(waveBounds);
            }
            if(map){
                const auto area=inset(mapBounds,-1,-1);
                cv.box(area,cv.t.screen);cv.mapState(pendingClear,c.wave);
                if(cv.pressed==MapButton)cv.gesture(c);
                invalidate(area);
            }
            if(dials){
                constexpr Rect dialBoxes[]={{16,272,109,100},{200,272,95,100},{295,272,95,100}};
                for(int i=0;i<3;++i)if(dials&(1u<<i)){
                    cv.box(dialBoxes[i],cv.t.body);
                    cv.knob(i,values,c);
                    if(i==0)cv.line(105,311,119,311,cv.t.divider,1.5);
                    invalidate(dialBoxes[i]);
                }
                if(feedback>=0&&feedback<3&&(dials&(1u<<feedback)))cv.gesture(c);
            }
        }
        if(full||trace)lastTrace=at;
        lastRepeatPlaying=repeatPlaying;lastEnabled=enabled;
        lastRun=running;lastPending=pendingClear;lastLive=live;lastKnobs=values;
        scopeRevision=rev;lastLane=lane;lastFocus=feedback;lastPress=pressed();
        lastBpm=bpm;lastBar=bar;
    }
    void close(){
        if(runtime&&runtime->editor==window)runtime->editor=nullptr;
        attached=false;bind(nullptr);zoomLink={};scaleChanged=nullptr;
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
        DWORD pos=GetMessagePos();POINT pt{GET_X_LPARAM(pos),GET_Y_LPARAM(pos)};
        if(p.drag>=0){SetCursor(LoadCursorW(nullptr,IDC_SIZENS));return TRUE;}
        if(ScreenToClient(hwnd,&pt)){
            const int cx=p.xAt(pt.x),cy=p.yAt(pt.y);
            bool hand=display::open.contains(cx,cy)||display::menu.contains(cx,cy)||display::save.contains(cx,cy)||
                      hit(buttons,cx,cy)>=0;
            SetCursor(LoadCursorW(nullptr,hand?IDC_HAND:IDC_ARROW));return TRUE;
        }
        break;
    }
    case WM_ERASEBKGND:return TRUE;
    case WM_PRINTCLIENT:
    case WM_PAINT:{
        PAINTSTRUCT state={};
        HDC dc=msg==WM_PAINT?BeginPaint(hwnd,&state):reinterpret_cast<HDC>(w);
        if(dc&&p.surface){
            const auto rc=msg==WM_PAINT?state.rcPaint:RECT{0,0,p.pixelWidth,p.pixelHeight};
            const int len=rc.right-rc.left,h=rc.bottom-rc.top;
            if(len>0&&h>0){
                BitBlt(dc,rc.left,rc.top,len,h,p.surface->dc,rc.left,rc.top,SRCCOPY);
                GdiFlush();
            }
        }
        if(msg==WM_PAINT)EndPaint(hwnd,&state);
        return 0;
    }
    case WM_TIMER:
        if(w==uiTimer&&p.attached){
            if(IsWindowVisible(hwnd)&&!IsIconic(GetAncestor(hwnd,GA_ROOT)))p.update();
            else p.cadence(false,false);
        }
        return 0;
    case WM_DROPFILES:p.drop(reinterpret_cast<HDROP>(w));return 0;
#ifdef WM_DPICHANGED_AFTERPARENT
    case WM_DPICHANGED_AFTERPARENT:
        if(p.attached&&p.scaleChanged)p.scaleChanged(p.zoomLink.token);
        break;
#endif
    case WM_LBUTTONDOWN:case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDOWN:case WM_RBUTTONDBLCLK:
        p.beginMouse(x,y,GET_Y_LPARAM(l),msg==WM_LBUTTONDBLCLK||msg==WM_RBUTTONDBLCLK,
                     msg==WM_RBUTTONDOWN||msg==WM_RBUTTONDBLCLK);
        p.update();return 0;
    case WM_LBUTTONUP:case WM_RBUTTONUP:
        p.finishMouse(x,y,msg==WM_RBUTTONUP);p.update();return 0;
    case WM_MOUSEMOVE:
        if(p.drag>=0){p.move(-double(GET_Y_LPARAM(l))/p.dpi,(w&MK_SHIFT)!=0);p.update();}
        return 0;
    case WM_MOUSEWHEEL:
        p.wheelAt({GET_X_LPARAM(l),GET_Y_LPARAM(l)},GET_WHEEL_DELTA_WPARAM(w),(w&MK_SHIFT)!=0);
        p.update();return 0;
    case WM_CAPTURECHANGED:
        if(p.button>=0)p.pendingClear=false;
        p.endGesture();p.update();return 0;
    case WM_SHOWWINDOW:
        if(!w){p.finishSeed(-1);p.cancel();p.endGesture();if(p.attached)p.cadence(false,false);}
        else p.update();
        break;
    case WM_KILLFOCUS:
        if(p.field&&reinterpret_cast<HWND>(w)==p.field)break;
        p.cancel();p.endGesture();p.update();break;
    case WM_CANCELMODE:
        p.finishSeed(-1);p.cancel();p.endGesture();p.update();break;
    case WM_DESTROY:p.close();break;
    case WM_NCDESTROY:
        p.close();p.window=nullptr;
        RemoveWindowSubclass(hwnd,events,id);break;
    }
    }catch(...){p.cancel();p.endGesture();return 0;}
    return DefSubclassProc(hwnd,msg,w,l);
}

struct Editor final:Runtime {
    using Runtime::Runtime;
    std::shared_ptr<Panel> panel;
    int zoomPercent=zoom::normal;
    ~Editor()override{display(nullptr);}
    static void rescale(void* token)noexcept{
        auto& e=*static_cast<Editor*>(token);
        if(!e.panel||!e.panel->ready())return;
        auto scale=dpiFactor(GetParent(e.panel->window));
        if(scale!=e.panel->dpi)resizeTo(e,e.zoomPercent,scale);
    }
    static void request(void* token,int percent)noexcept{
        auto& e=*static_cast<Editor*>(token);
        if(e.panel&&e.zoomPercent!=percent)resizeTo(e,percent,e.panel->dpi);
    }
    static void resizeTo(Editor& e,int percent,double scale)noexcept{
        if(!zoom::supported(percent)||!e.editor||!e.panel||!e.panel->ready())return;
        try{
            const auto keep=e.panel;auto& p=*keep;
            int w=scaled(reui::pointsAt(width,percent),scale),h=scaled(reui::pointsAt(height,percent),scale);
            auto surface=std::make_unique<Surface>(w,h);
            if(!surface->pixels)return;
            if(!SetWindowPos(e.editor,nullptr,0,0,w,h,SWP_NOMOVE|SWP_NOACTIVATE|SWP_NOZORDER))return;
            if(!p.attached||p.runtime!=&e)return;
            p.pixelWidth=w;p.pixelHeight=h;p.surface=std::move(surface);
            e.zoomPercent=p.percent=percent;p.dpi=scale;
            if(p.typing)p.layoutSeed();
            p.update(true);e.notify(fl::Resized);
        }catch(...){}
    }
    void display(HWND parent)override{
        if(panel&&panel->window){panel->close();DestroyWindow(panel->window);}
        editor=nullptr;panel.reset();
        if(!parent||!IsWindow(parent))return;
        try{
            const double scale=dpiFactor(parent);
            const int w=scaled(reui::pointsAt(width,zoomPercent),scale),h=scaled(reui::pointsAt(height,zoomPercent),scale);
            auto p=std::make_shared<Panel>(this,w,h,zoomPercent,scale);
            if(!p->surface->pixels)return;
            HWND child=CreateWindowExW(WS_EX_ACCEPTFILES,L"STATIC",L"RE RAND Tool",
                WS_CHILD|WS_CLIPSIBLINGS|WS_CLIPCHILDREN|SS_NOTIFY,0,0,w,h,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!child)return;
            p->window=child;p->zoomLink={this,request};p->scaleChanged=rescale;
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
