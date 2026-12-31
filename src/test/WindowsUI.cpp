// All events target a temporary host fixture owned by this executable.
// No FL installation, user projects, real input or desktop capture needed.
#include "ControllerCases.hpp"
#include "../windows/WinEditor.cpp"
#include "Images.hpp"
#include <cstdio>

namespace {
using namespace sml;
using namespace sml::win;
struct PrivatePreferences {
    HKEY temporary=nullptr;
    std::wstring name;
    PrivatePreferences(){
        name=format(L"Software\\RERTTest-%08lx-%08lx",GetCurrentProcessId(),GetTickCount());
        DWORD disposition=0;
        assert(RegCreateKeyExW(HKEY_CURRENT_USER,name.c_str(),0,nullptr,REG_OPTION_NON_VOLATILE,
                              KEY_ALL_ACCESS,nullptr,&temporary,&disposition)==ERROR_SUCCESS);
        assert(disposition==REG_CREATED_NEW_KEY);
        assert(RegOverridePredefKey(HKEY_CURRENT_USER,temporary)==ERROR_SUCCESS);
    }
    ~PrivatePreferences(){
        assert(RegOverridePredefKey(HKEY_CURRENT_USER,nullptr)==ERROR_SUCCESS);
        assert(RegCloseKey(temporary)==ERROR_SUCCESS);
        assert(RegDeleteTreeW(HKEY_CURRENT_USER,name.c_str())==ERROR_SUCCESS);
    }
};
Path absolute(const wchar_t* leaf){
    wchar_t full[32768]{};DWORD n=GetFullPathNameW(leaf,32768,full,nullptr);
    assert(n&&n<32768);return full;
}
struct TestWindow {
    HWND h=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"RE RAND Tool test",WS_POPUP,
        0,0,2400,1800,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    TestWindow(){assert(h&&!IsWindowVisible(h));}
    ~TestWindow(){if(h)assert(DestroyWindow(h));}
};
void lifetime(Factory factory){
    Host host{};
    auto exercise=[&](int n){
        for(int i=0;i<n;++i){
            TestWindow parent;Handle fx(factory(&host,20));
            fx->Dispatcher(fl::ShowEditor,0,Word(parent.h));
            HWND w=fx->editor;
            assert(w&&GetParent(w)==parent.h&&GetWindow(parent.h,GW_CHILD)==w);
            assert(GetClassLongPtrW(w,GCL_STYLE)&CS_DBLCLKS);
            RECT box{};assert(GetClientRect(w,&box));
            assert(box.right==scaled(396,dpiFactor(parent.h))&&box.bottom==scaled(288,dpiFactor(parent.h)));
            switch(i%4){
            case 0:fx->Dispatcher(fl::ShowEditor,0,0);assert(!fx->editor&&!IsWindow(w));break;
            case 1:assert(DestroyWindow(parent.h));parent.h=nullptr;
                assert(!IsWindow(w)&&!fx->editor);fx->Dispatcher(fl::ShowEditor,0,0);break;
            case 2:fx->Dispatcher(fl::ShowEditor,0,Word(parent.h));
                assert(fx->editor&&GetWindow(parent.h,GW_CHILD)==fx->editor);
                assert(!GetWindow(fx->editor,GW_HWNDNEXT));break;
            case 3:break;
            }
            fx.reset();if(parent.h)assert(!GetWindow(parent.h,GW_CHILD));
        }
    };
    exercise(4);
    const DWORD before=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS),user=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
    exercise(48);
    const DWORD after=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS),u2=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
    std::printf("PASS  48 editor close/reopen/destroy cycles, GDI %lu -> %lu, USER %lu -> %lu\n",before,after,user,u2);
    assert(after<=before+2&&u2<=user+2);
}
struct Mouse {
    HWND h;
    LPARAM pt(int x,int y){
        RECT size{};assert(GetClientRect(h,&size));
        return MAKELPARAM(MulDiv(size.right,x,528),MulDiv(size.bottom,y,384));
    }
    void send(UINT event,int x,int y,WPARAM mode=0){SendMessageW(h,event,mode,pt(x,y));}
    void tap(int x,int y,bool right=false,bool twice=false){
        send(right?WM_RBUTTONDOWN:twice?WM_LBUTTONDBLCLK:WM_LBUTTONDOWN,x,y,right?MK_RBUTTON:MK_LBUTTON);
        send(right?WM_RBUTTONUP:WM_LBUTTONUP,x,y);
    }
    void drag(int x,int y,int dy,bool shift=false){
        send(WM_LBUTTONDOWN,x,y,MK_LBUTTON);send(WM_MOUSEMOVE,x,y+dy,MK_LBUTTON|(shift?MK_SHIFT:0));
        send(WM_LBUTTONUP,x,y+dy);
    }
    void wheel(int x,int y,int step){
        LPARAM z=pt(x,y);
        POINT pt0{GET_X_LPARAM(z),GET_Y_LPARAM(z)};assert(ClientToScreen(h,&pt0));
        SendMessageW(h,WM_MOUSEWHEEL,MAKEWPARAM(0,step*WHEEL_DELTA),MAKELPARAM(pt0.x,pt0.y));
    }
    void drop(const Path& file){
        const auto size=sizeof(DROPFILES)+sizeof(wchar_t)*(file.size()+2);
        HGLOBAL block=GlobalAlloc(GHND,size);assert(block);
        auto* f=static_cast<DROPFILES*>(GlobalLock(block));assert(f);f->pFiles=sizeof(DROPFILES);f->fWide=TRUE;
        std::memcpy(f+1,file.c_str(),sizeof(wchar_t)*file.size());GlobalUnlock(block);
        SendMessageW(h,WM_DROPFILES,WPARAM(block),0);
    }
    // Read only the editor's own client pixels.
    std::vector<uint32_t> capture(const wchar_t* name=nullptr){
        RECT size{};assert(GetClientRect(h,&size));Surface dib(size.right,size.bottom);assert(dib.pixels);
        SendMessageW(h,WM_PRINTCLIENT,WPARAM(dib.dc),PRF_CLIENT);GdiFlush();
        if(name){
            Gdiplus::Bitmap image(dib.w,dib.h,4*dib.w,PixelFormat32bppRGB,reinterpret_cast<BYTE*>(dib.pixels));
            savePNG(image,name);
        }
        const auto count=size_t(dib.w)*dib.h;
        assert((dib.pixels[0]&0xffffffu)==reui::dark.outside||(dib.pixels[0]&0xffffffu)==reui::light.outside);
        return {dib.pixels,dib.pixels+count};
    }
};
void exerciseDLL(Factory make){
    TestWindow parent;
    Host host{};
    Handle obj(make(&host,20));
    Fx* fx=obj.get();assert(fx&&fx->info->params==20&&fx->info->controllers==1);
    fx->Dispatcher(fl::ShowEditor,0,Word(parent.h));assert(fx->editor);
    HWND w=fx->editor;Mouse mouse{w};
    assert(GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_ACCEPTFILES);
    const auto startImage=mouse.capture(L"Default.png");
    assert(get(fx,Waveform)==8192&&get(fx,Seed)==67);
    const auto initialSine=dump(fx);
    set(fx,Seed,0);set(fx,Waveform,0);loadRecord(fx,initialSine);
    assert(get(fx,Waveform)==8192&&get(fx,Seed)==67);
    set(fx,Waveform,0);mouse.tap(121,18);
    assert(get(fx,Seed)==67);mouse.capture(L"Seed67.png");
    const auto init=dump(fx);
    mouse.tap(23,21);assert(get(fx,Bypass)==65536);
    assert(mouse.capture()!=startImage);
    mouse.tap(23,21);assert(get(fx,Bypass)==0);
    mouse.tap(46,68);fx->NewTick();assert(host.count==1);
    mouse.tap(430,348);assert(get(fx,Hold)==65536);mouse.tap(430,348);assert(get(fx,Hold)==0);
    mouse.tap(48,68);fx->NewTick();assert(host.count==1);
    mouse.tap(149,326);assert(get(fx,Sync)==65536);
    const auto division=get(fx,Division);mouse.wheel(72,319,-1);assert(get(fx,Division)<division);
    mouse.tap(136,359);assert(get(fx,Boost)==0);
    mouse.tap(143,294);assert(get(fx,Sync)==0);mouse.tap(136,359);assert(get(fx,Boost)==65536);
    const auto rate=get(fx,Rate);
    mouse.tap(70,324);assert(rate==get(fx,Rate));
    mouse.drag(70,325,-54);assert(get(fx,Rate)>rate);const auto larger=get(fx,Rate);
    mouse.drag(70,325,54,true);assert(get(fx,Rate)<larger&&get(fx,Rate)>rate);
    mouse.tap(70,320,false,true);assert(get(fx,Rate)==rate);
    mouse.drag(525,380,170);assert(host.resizes==0);
    mouse.tap(72,243,true);mouse.tap(51,67,true);assert(host.kills==0);
    mouse.tap(72,243,true);SendMessageW(w,WM_KEYDOWN,VK_ESCAPE,0);assert(host.kills==0);
    mouse.tap(72,243,true);mouse.tap(72,243);assert(host.kills==1&&host.killedTag==20);
    mouse.tap(460,67);assert(get(fx,Repeat)==65536);
    const auto seed=get(fx,Seed);
    mouse.tap(356,67);assert(get(fx,Seed)==seed);
    mouse.tap(415,67);assert(get(fx,Seed)!=seed);
    mouse.tap(356,67,false,true);
    HWND edit=FindWindowExW(w,nullptr,L"EDIT",nullptr);assert(edit&&GetFocus()==edit);
    assert(SetWindowTextW(edit,L"65536"));SendMessageW(edit,WM_KEYDOWN,VK_RETURN,0);
    assert(GetFocus()==edit);
    assert(SetWindowTextW(edit,L"１２３４５"));SendMessageW(edit,WM_KEYDOWN,VK_RETURN,0);
    assert(get(fx,Seed)==12345&&GetFocus()==w);
    mouse.tap(360,67,false,true);assert(GetFocus()==edit);
    assert(SetWindowTextW(edit,L"333"));SendMessageW(edit,WM_KEYDOWN,VK_ESCAPE,0);
    assert(get(fx,Seed)==12345);
    loadRecord(fx,init);mouse.tap(121,18);
    set(fx,Seed,12345);set(fx,Repeat,65536);mouse.tap(121,18);
    auto dark=mouse.capture(L"RandomDark.png");
    auto state=dump(fx);mouse.drop(absolute(L"Light.rertskin"));assert(state==dump(fx));
    auto light=mouse.capture(L"RandomLight.png");assert(light!=dark);
    mouse.drop(absolute(L"Dark.rertskin"));assert(mouse.capture()==dark);
    mouse.tap(48,67);fx->NewTick();int n=host.count;
    auto id=name(fx,7,0);
    const auto p=absolute(L"View-预设.rertpreset");
    Parameters knobs;knobs.set(Waveform,fromPlain(Waveform,int(Wave::Triangle)));
    knobs.set(Steps,fromPlain(Steps,15));knobs.set(WaveShape,.65);knobs.set(Seed,fromPlain(Seed,4892));
    assert(savePreset(p,Preset::capture(knobs)));
    mouse.drop(p);assert(DeleteFileW(p.c_str()));
    assert(get(fx,Waveform)==16384&&get(fx,Steps)==27307&&name(fx,1,run::parameterIndex(Steps),get(fx,Steps))=="15"&&get(fx,Seed)==4892&&name(fx,7,0)==id);
    fx->NewTick();assert(host.count>n&&host.kills==1);mouse.tap(47,67);fx->NewTick();
    mouse.tap(90,17);mouse.capture(L"ShapeSteps.png");
    const auto saved=dump(fx);
    for(int i=0;i<9;i++){
        set(fx,Waveform,i*8192);mouse.tap(100,23);const auto v=mouse.capture();
        assert(v!=light);assert(get(fx,Waveform)==i*8192);
    }
    loadRecord(fx,saved);mouse.tap(120,21);assert(dump(fx)==saved);
    loadRecord(fx,init);mouse.tap(100,20);mouse.tap(360,67,false,true);assert(GetFocus()==edit);
    assert(SetWindowTextW(edit,L"55555"));set(fx,Seed,123);mouse.tap(100,20);assert(get(fx,Seed)==123);
    fx->Dispatcher(fl::ShowEditor,0,0);assert(!fx->editor&&!IsWindow(edit));
    std::puts("PASS  DLL client rendering, power, Run/Stop, Hold, Sync, x10, normal/fine Rate, wheel, Seed, clear, drops, all waves");
}
}
#include "PanelChecks.hpp"
int wmain(int argc,wchar_t** argv){
    assert(argc==2);
    std::setvbuf(stdout,nullptr,_IONBF,0);
    _set_error_mode(_OUT_TO_STDERR);
    Apartment apartment;
    ULONG_PTR token=0;Gdiplus::GdiplusStartupInput startup;
    assert(Gdiplus::GdiplusStartup(&token,&startup,nullptr)==Gdiplus::Ok);
    {
        PrivatePreferences preferences;
        HMODULE library=LoadLibraryExW(absolute(argv[1]).c_str(),nullptr,
                            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);assert(library);
        const auto raw=GetProcAddress(library,"CreatePlugInstance");assert(raw);
        Factory make{};static_assert(sizeof raw==sizeof make);std::memcpy(&make,&raw,sizeof raw);
        lifetime(make);exerciseDLL(make);menuTests();fileTests();zoomTests();frameTests();
        assert(FreeLibrary(library));
    }
    Gdiplus::GdiplusShutdown(token);
    std::puts("All Windows UI checks passed.");
}
