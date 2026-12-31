#pragma once
#include <gdiplus.h>
#include <vector>

// PNG captures from the same WM_PRINTCLIENT surface that the editor blits.
inline void savePNG(Gdiplus::Bitmap& bitmap,const wchar_t* file){
    UINT count=0,size=0;
    assert(Gdiplus::GetImageEncodersSize(&count,&size)==Gdiplus::Ok&&count&&size);
    std::vector<BYTE> bytes(size);
    auto* data=reinterpret_cast<Gdiplus::ImageCodecInfo*>(bytes.data());
    assert(Gdiplus::GetImageEncoders(count,size,data)==Gdiplus::Ok);
    for(unsigned n=0;n<count;++n){
        if(!std::wcscmp(data[n].MimeType,L"image/png")){
            assert(bitmap.Save(file,&data[n].Clsid,nullptr)==Gdiplus::Ok);
            return;
        }
    }
    assert(false&&"Missing PNG encoder");
}
