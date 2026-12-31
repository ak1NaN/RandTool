#pragma once
#include "Files.hpp"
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

enum Action : unsigned {
    LoadSkin=1001,LoadPreset,SavePreset,ShowFolder,ChooseFolder,DefaultFolder,Initialize,LightTheme,
    ZoomBase=2000,QuickBase=3000
};
struct Popup {
    HMENU handle=CreatePopupMenu();
    std::array<std::unique_ptr<Surface>,waveCount> icons;
    Popup()=default;
    Popup(const Popup&)=delete;
    ~Popup(){if(handle)DestroyMenu(handle);}
    void add(unsigned id,const Path& name,bool current=false){
        AppendMenuW(handle,MF_STRING|(current?MF_CHECKED:0),id,name.c_str());
    }
    void separator(){AppendMenuW(handle,MF_SEPARATOR,0,nullptr);}
    void icon(unsigned i,double scale){
        if(!handle||i>=waveCount)return;
        const int w=int(std::lround(28*scale)),h=int(std::lround(16*scale));
        icons[i]=std::make_unique<Surface>(w,h);
        auto& icon=*icons[i];if(!icon.pixels)return;
        std::fill_n(icon.pixels,w*h,0u);
        Raster g(icon.pixels,w,h,28,16);
        const auto system=GetSysColor(COLOR_MENUTEXT);
        const auto ink=Color(GetRValue(system)<<16|GetGValue(system)<<8|GetBValue(system));
        Config c(Values{});c.wave=Wave(i);c.seed=sml::defaultSeed;c.skew=0.;c.pulse=.5;
        XY last{};
        for(int j=0;j<=104;j++){
            const double t=j/104.,cy=t*(hasSeed(c.wave)&&c.wave!=Wave::Stray?5.99:1.999);
            XY p{1.+26.*t,13.-10.*waveformValue(c,int64_t(cy),cy-std::floor(cy))};
            if(j){
                if(hardEdges(c.wave)&&last.y!=p.y){
                    g.line(last.x,last.y,p.x,last.y,ink,1.45,true);last.x=p.x;
                }
                g.line(last.x,last.y,p.x,p.y,ink,1.45,true);
            }
            last=p;
        }
        // The menu owns no bitmaps. Stop selecting this DIB before handing
        // it to Win32, and keep it alive until the popup has been destroyed.
        SelectObject(icon.dc,icon.prior);icon.prior=nullptr;
        MENUITEMINFOW item{};item.cbSize=sizeof(item);item.fMask=MIIM_BITMAP;item.hbmpItem=icon.dib;
        SetMenuItemInfoW(handle,i+1,FALSE,&item);
    }
    void waveforms(Wave active,double scale){
        for(unsigned i=0;i<waveCount;i++){add(i+1,ascii(waves[i]),Wave(i)==active);icon(i,scale);}
    }
    void appearance(int percent,bool custom,Theme theme){
        add(LoadPreset,L"Load Preset…");add(SavePreset,L"Save Preset…");
        add(ShowFolder,L"Show Preset Folder");add(ChooseFolder,L"Choose Preset Folder…");
        if(custom)add(DefaultFolder,L"Use Default Preset Folder");
        separator();add(Initialize,L"Initialize RE RAND Tool");separator();
        add(LightTheme,L"Light Theme",theme==Theme::Light);add(LoadSkin,L"Load Skin…");
        Popup zoom;
        if(zoom.handle){
            for(const auto z:reui::zoomValues)zoom.add(ZoomBase+z,std::to_wstring(z)+L"%",percent==z);
            if(AppendMenuW(handle,MF_POPUP,reinterpret_cast<UINT_PTR>(zoom.handle),L"Zoom"))zoom.handle=nullptr;
        }
    }
    void quick(const std::vector<Path>& files,bool initial,const Path& recent){
        add(Initialize,L"Default",initial);
        if(files.empty())return;
        separator();AppendMenuW(handle,MF_STRING|MF_GRAYED,0,L"User Presets");
        for(unsigned i=0;i<files.size();++i){
            auto s=files[i].substr(files[i].rfind(L'\\')+1);
            s.resize(s.size()-std::wcslen(presetSuffix));
            size_t n=0;
            while((n=s.find(L'&',n))!=Path::npos){s.insert(n,1,L'&');n+=2;}
            add(QuickBase+i,s,_wcsicmp(recent.c_str(),files[i].c_str())==0);
        }
    }
};

struct Apartment {
    HRESULT status=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
    ~Apartment(){if(SUCCEEDED(status))CoUninitialize();}
};
template<class T>struct Com {
    T* value=nullptr;
    Com()=default;
    Com(const Com&)=delete;
    ~Com(){if(value)value->Release();}
    T* operator->()const{return value;}
};
struct Dialog {
    Apartment com;
    Com<IFileDialog> chooser;
    HRESULT prepare(unsigned action,const Path& initial){
        const bool save=action==SavePreset;
        const bool folder=action==ChooseFolder;
        const bool skin=action==LoadSkin;
        auto result=CoCreateInstance(save?CLSID_FileSaveDialog:CLSID_FileOpenDialog,nullptr,
                                     CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&chooser.value));
        if(FAILED(result))return result;
        FILEOPENDIALOGOPTIONS flags=0;
        chooser->GetOptions(&flags);
        flags|=FOS_FORCEFILESYSTEM|FOS_DONTADDTORECENT|FOS_NOCHANGEDIR|FOS_PATHMUSTEXIST|FOS_NODEREFERENCELINKS;
        if(save)flags|=FOS_OVERWRITEPROMPT;
        else if(folder)flags|=FOS_PICKFOLDERS;
        else flags|=FOS_FILEMUSTEXIST;
        result=chooser->SetOptions(flags);
        if(FAILED(result))return result;
        if(!folder){
            COMDLG_FILTERSPEC filter{skin?L"RE RAND Tool Skin":L"RE RAND Tool Preset",
                                       skin?L"*.rertskin":L"*.rertpreset"};
            result=chooser->SetFileTypes(1,&filter);
            if(FAILED(result))return result;
            chooser->SetDefaultExtension(skin?L"rertskin":L"rertpreset");
            if(save)chooser->SetFileName(L"RE RAND Tool.rertpreset");
        }
        chooser->SetTitle(save?L"Save RE RAND Tool Preset":folder?L"Choose Preset Folder":
                          skin?L"Load RE RAND Tool Skin":L"Load RE RAND Tool Preset");
        if(!initial.empty()){
            Com<IShellItem> root;
            if(SUCCEEDED(SHCreateItemFromParsingName(initial.c_str(),nullptr,IID_PPV_ARGS(&root.value))))
                chooser->SetFolder(root.value);
        }
        return S_OK;
    }
    HRESULT show(HWND owner,Path& selection){
        auto result=chooser->Show(owner);
        if(FAILED(result))return result;
        Com<IShellItem> chosen;
        result=chooser->GetResult(&chosen.value);if(FAILED(result))return result;
        PWSTR path=nullptr;
        result=chosen->GetDisplayName(SIGDN_FILESYSPATH,&path);
        if(SUCCEEDED(result)&&path){selection=path;CoTaskMemFree(path);}
        return result;
    }
};
}
