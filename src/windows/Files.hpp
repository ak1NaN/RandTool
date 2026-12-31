#pragma once
#include "WinDraw.hpp"
#include <shlobj.h>
#include <shlwapi.h>
#include <commdlg.h>
#include <shellapi.h>

namespace sml::win {
using Path=std::wstring;
constexpr wchar_t registryRoot[]=L"Software\\ak1NaN\\RE RAND Tool";
constexpr wchar_t presetSuffix[]=L".rertpreset",skinSuffix[]=L".rertskin";
inline bool localPath(const Path& path){
    return path.size()>=3&&path.size()<32760&&
        ((path[0]>=L'A'&&path[0]<=L'Z')||(path[0]>=L'a'&&path[0]<=L'z'))&&
        path[1]==L':'&&path[2]==L'\\'&&path.find(L':',2)==Path::npos&&path.find(L'\0')==Path::npos;
}
inline bool extension(const Path& path,const wchar_t* suffix){
    const auto length=std::wcslen(suffix);
    return path.size()>length&&_wcsicmp(path.c_str()+path.size()-length,suffix)==0;
}
inline Path join(const Path& dir,const Path& file){
    return dir.empty()?Path{}:dir+(dir.back()==L'\\'?L"":L"\\")+file;
}
inline bool regular(DWORD flags){
    return flags!=INVALID_FILE_ATTRIBUTES&&!(flags&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_DEVICE|FILE_ATTRIBUTE_REPARSE_POINT));
}
struct FileHandle {
    HANDLE h;
    explicit FileHandle(HANDLE f):h(f){}
    FileHandle(const FileHandle&)=delete;
    ~FileHandle(){close();}
    void close(){if(h!=INVALID_HANDLE_VALUE){CloseHandle(h);h=INVALID_HANDLE_VALUE;}}
};
template<size_t N>
inline size_t smallFile(const Path& path,std::array<uint8_t,N>& data){
    if(!localPath(path)||!regular(GetFileAttributesW(path.c_str())))return 0;
    FileHandle f(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,
                             OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
    if(f.h==INVALID_HANDLE_VALUE||GetFileType(f.h)!=FILE_TYPE_DISK)return 0;
    BY_HANDLE_FILE_INFORMATION info{};
    if(!GetFileInformationByHandle(f.h,&info)||!regular(info.dwFileAttributes)||
       info.nFileSizeHigh||!info.nFileSizeLow||info.nFileSizeLow>N)return 0;
    DWORD n=0;
    if(!ReadFile(f.h,data.data(),info.nFileSizeLow,&n,nullptr)||n!=info.nFileSizeLow)return 0;
    return n;
}
inline bool readPreset(const Path& file,Preset& result){
    if(!extension(file,presetSuffix))return false;
    Preset::Bytes bytes{};
    const auto n=smallFile(file,bytes);
    return Preset::decode(bytes.data(),n,result);
}
inline bool savePreset(const Path& file,const Preset& settings){
    if(!localPath(file)||!extension(file,presetSuffix)||!settings.valid())return false;
    const auto flags=GetFileAttributesW(file.c_str());
    if(flags!=INVALID_FILE_ATTRIBUTES&&(!regular(flags)||(flags&FILE_ATTRIBUTE_READONLY)))return false;
    if(flags==INVALID_FILE_ATTRIBUTES&&GetLastError()!=ERROR_FILE_NOT_FOUND)return false;
    const auto bytes=settings.encode();
    const auto dir=file.substr(0,file.rfind(L'\\')+1);
    static std::atomic<unsigned> counter{0};
    for(unsigned attempt=0;attempt<16;++attempt){
        const auto tmp=dir+format(L".rert-%08lx-%08x.tmp",GetCurrentProcessId(),++counter);
        FileHandle h(CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
        if(h.h==INVALID_HANDLE_VALUE){
            if(GetLastError()==ERROR_FILE_EXISTS)continue;
            return false;
        }
        DWORD n=0;
        const bool written=WriteFile(h.h,bytes.data(),DWORD(bytes.size()),&n,nullptr)&&n==bytes.size()&&FlushFileBuffers(h.h);
        h.close();
        const DWORD replace=flags==INVALID_FILE_ATTRIBUTES?0:MOVEFILE_REPLACE_EXISTING;
        if(written&&MoveFileExW(tmp.c_str(),file.c_str(),replace|MOVEFILE_WRITE_THROUGH))return true;
        DeleteFileW(tmp.c_str());return false;
    }
    return false;
}

// The only valid content is a two-string JSON object. Recognize escaped
// ASCII as well as the literal strings produced by the Mac version.
inline bool parseSkin(std::string_view in,Theme& result){
    if(in.empty()||in.size()>1024)return false;
    if(in.substr(0,3)=="\xef\xbb\xbf")in.remove_prefix(3);
    auto spaces=[&](){
        while(!in.empty()&&(in.front()==' '||in.front()=='\t'||in.front()=='\n'||in.front()=='\r'))in.remove_prefix(1);
    };
    auto token=[&](char c){
        spaces();if(in.empty()||in.front()!=c)return false;
        in.remove_prefix(1);return true;
    };
    auto get=[&](std::string& s){
        if(!token('"'))return false;
        while(!in.empty()){
            unsigned value=static_cast<unsigned char>(in.front());in.remove_prefix(1);
            if(value=='"')return true;
            if(value=='\\'){
                if(in.size()<5||in.front()!='u')return false;
                in.remove_prefix(1);value=0;
                for(int i=0;i<4;i++){
                    const char c=in.front();in.remove_prefix(1);
                    if(c>='0'&&c<='9')value=value*16+c-'0';
                    else if(c>='a'&&c<='f')value=value*16+c-'a'+10;
                    else if(c>='A'&&c<='F')value=value*16+c-'A'+10;
                    else return false;
                }
            }
            if(value<32||value>=127||s.size()>32)return false;
            s.push_back(char(value));
        }
        return false;
    };
    if(!token('{'))return false;
    bool version=false,chosen=false;
    Theme next=Theme::Dark;
    for(int i=0;i<2;i++){
        std::string key,value;
        if((i&&!token(','))||!get(key)||!token(':')||!get(value))return false;
        if(!version&&key=="format"&&value=="RE RAND Tool Skin 1")version=true;
        else if(!chosen&&key=="theme"&&(value=="light"||value=="dark")){
            next=value=="light"?Theme::Light:Theme::Dark;chosen=true;
        }else return false;
    }
    if(!version||!chosen||!token('}'))return false;
    spaces();if(!in.empty())return false;
    result=next;return true;
}
inline bool readSkin(const Path& file,Theme& theme){
    if(!extension(file,skinSuffix))return false;
    std::array<uint8_t,1024> bytes{};
    const auto n=smallFile(file,bytes);
    return n&&parseSkin({reinterpret_cast<const char*>(bytes.data()),n},theme);
}

// Preferences are local to this Windows account. Never write them to the
// project, the DLL folder, or an audio thread. Only the theme is polled.
struct Settings {
    std::atomic<Theme> theme{Theme::Dark};
    Settings(){
        DWORD v=0,size=sizeof v;
        if(RegGetValueW(HKEY_CURRENT_USER,registryRoot,L"LightTheme",RRF_RT_REG_DWORD,nullptr,&v,&size)==ERROR_SUCCESS&&v==1)
            theme=Theme::Light;
    }
    void select(Theme choice){
        theme.store(choice);
        const DWORD light=choice==Theme::Light;
        RegSetKeyValueW(HKEY_CURRENT_USER,registryRoot,L"LightTheme",REG_DWORD,&light,sizeof light);
    }
};
inline Settings& settings(){static Settings shared;return shared;}
struct Library {
    Path configured;
    explicit Library(bool load=true){
        if(!load)return;
        DWORD size=0;
        if(RegGetValueW(HKEY_CURRENT_USER,registryRoot,L"PresetDirectory",RRF_RT_REG_SZ,nullptr,nullptr,&size)!=ERROR_SUCCESS||
           size<2||size>65536)return;
        std::vector<wchar_t> value(size/sizeof(wchar_t)+1);
        if(RegGetValueW(HKEY_CURRENT_USER,registryRoot,L"PresetDirectory",RRF_RT_REG_SZ,nullptr,value.data(),&size)==ERROR_SUCCESS&&
           localPath(value.data()))configured=value.data();
    }
    static bool usable(const Path& dir){
        if(!localPath(dir))return false;
        const auto flags=GetFileAttributesW(dir.c_str());
        if(flags==INVALID_FILE_ATTRIBUTES||!(flags&FILE_ATTRIBUTE_DIRECTORY))return false;
        FileHandle file(CreateFileW(dir.c_str(),FILE_LIST_DIRECTORY,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                                    nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr));
        return file.h!=INVALID_HANDLE_VALUE;
    }
    static Path defaultFolder(){
        PWSTR documents=nullptr;
        if(FAILED(SHGetKnownFolderPath(FOLDERID_Documents,KF_FLAG_DEFAULT,nullptr,&documents)))return {};
        Path dir=join(documents,L"ak1NaN\\RE RAND Tool\\Presets");CoTaskMemFree(documents);
        return dir;
    }
    bool choose(const Path& dir){
        if(!dir.empty()&&!usable(dir))return false;
        auto status=dir.empty()?RegDeleteKeyValueW(HKEY_CURRENT_USER,registryRoot,L"PresetDirectory"):
            RegSetKeyValueW(HKEY_CURRENT_USER,registryRoot,L"PresetDirectory",REG_SZ,dir.c_str(),DWORD((dir.size()+1)*sizeof(wchar_t)));
        if(status!=ERROR_SUCCESS&&!(dir.empty()&&status==ERROR_FILE_NOT_FOUND))return false;
        configured=dir;return true;
    }
    Path folder(bool create=false)const{
        const auto path=configured.empty()?defaultFolder():configured;
        if(!localPath(path))return {};
        if(create&&configured.empty()&&!usable(path))SHCreateDirectoryExW(nullptr,path.c_str(),nullptr);
        return usable(path)?path:Path{};
    }
    std::vector<Path> presets()const{
        const auto root=folder();if(root.empty())return {};
        std::vector<Path> result;
        WIN32_FIND_DATAW file{};
        HANDLE h=FindFirstFileW(join(root,L"*.rertpreset").c_str(),&file);
        if(h==INVALID_HANDLE_VALUE)return result;
        struct Close {HANDLE h;~Close(){FindClose(h);}} close{h};
        int n=0;
        do{
            if(++n>2048||result.size()>=128)break;
            if(regular(file.dwFileAttributes)&&!(file.dwFileAttributes&(FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_SYSTEM))&&
                file.cFileName[0]!=L'.'&&extension(file.cFileName,presetSuffix))
                result.emplace_back(join(root,file.cFileName));
        }while(FindNextFileW(h,&file));
        std::sort(result.begin(),result.end(),[](const Path& a,const Path& b){return StrCmpLogicalW(a.c_str(),b.c_str())<0;});
        return result;
    }
};
}
