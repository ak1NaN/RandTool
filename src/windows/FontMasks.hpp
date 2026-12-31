#pragma once
// The DLL contains one independent, lossless block per panel size.
// Open windows of the same size share a block. No per-frame decompression,
// no process-wide cache of decoded pixels, and no work on controller ticks.
#include "../fonts/GlyphPack.hpp"
#include <memory>
#include <mutex>

namespace sml::win {
class FontMasks {
    coverage::Page page;
    struct Resource {
        const uint8_t* data=nullptr;
        size_t bytes=0;
        Resource()noexcept{
            static const int marker=0;
            HMODULE module=nullptr;
            if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   reinterpret_cast<LPCWSTR>(&marker),&module))return;
            auto res=FindResourceW(module,MAKEINTRESOURCEW(102),RT_RCDATA);
            if(!res)return;
            auto handle=LoadResource(module,res);
            if(!handle)return;
            data=static_cast<const uint8_t*>(LockResource(handle));
            bytes=SizeofResource(module,res);
        }
    };
    static uint32_t shade(uint32_t back,uint32_t ink,unsigned a)noexcept{
        if(a==255)return ink|0xff000000u;
        if(!a)return back;
        const auto channel=[&](unsigned bits){
            const unsigned s=((ink>>bits)&255)*a+((back>>bits)&255)*(255-a);
            return (s/255)<<bits;
        };
        return 0xff000000u|channel(16)|channel(8)|channel(0);
    }
public:
    using View=std::shared_ptr<const FontMasks>;
    static View acquire(int px)noexcept{
        if(px<264||px>2376)return {};
        static const Resource file;
        if(!file.data)return {};
        const int slot=coverage::slotFor(file.data,file.bytes,unsigned(px));
        if(slot<0)return {};
        try{
            static std::mutex guard;
            static std::array<std::weak_ptr<const FontMasks>,coverage::maxPages> open;
            {
                std::lock_guard<std::mutex> lock(guard);
                if(auto existing=open[slot].lock())return existing;
            }
            auto result=std::make_shared<FontMasks>();
            if(!result->page.load(file.data,file.bytes,px))return {};
            std::lock_guard<std::mutex> lock(guard);
            if(auto existing=open[slot].lock())return existing;
            open[slot]=result;
            return result;
        }catch(...){
            // An unavailable block can always fall back to the Inter outlines.
            return {};
        }
    }
    static uint32_t face(double fit,bool bold,uint32_t ink)noexcept{
        const unsigned tone=(ink==0x191919||ink==0x242424)?1u:ink==0xa0a0a0?2u:
                            (ink==0xdfdfdf||ink==0x06ecff)?3u:0u;
        return coverage::keyFor(0,unsigned(std::lround(fit*65535.)),(bold?4u:0u)+tone);
    }
    bool draw(Raster& target,uint32_t faceId,unsigned code,double x,int baseline,uint32_t color)const noexcept{
        if(code>255)return false;
        const auto* row=page.lookup(faceId|(code<<24));
        if(!row)return false;
        const int home=int(std::floor(x));
        const int grid=row->count;
        const int phase=std::clamp(int((x-home)*grid),0,grid-1);
        const auto& g=row->phase[phase];
        const int x0=home+g.x,y0=baseline+g.y;
        if(x0<target.clip.x0||x0+g.w>target.clip.x1||y0<target.clip.y0||y0+g.h>target.clip.y1)return false;
        const auto* src=page.alpha.data()+g.start;
        for(int y=0;y<g.h;++y){
            auto* dst=target.dst+(y0+y)*target.stride+x0;
            for(int i=0;i<g.w;++i)dst[i]=shade(dst[i],color,*src++);
        }
        return true;
    }
};
}
