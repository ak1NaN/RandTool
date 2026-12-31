#pragma once
// One independent, lossless stream for each physical panel size.
// The Windows library only includes the reader. The optional macOS
// generator builds the writer with RE_FONT_BUILD.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>
#ifdef RE_FONT_BUILD
#include <map>
#include <tuple>
#include <stdexcept>
#endif

namespace sml::win::coverage {
using Byte=uint8_t;
using Bytes=std::vector<Byte>;
using Word=uint32_t;
constexpr Word keyFor(unsigned code,unsigned fit,unsigned tone)noexcept{
    // Put similar ink weights next to each other in the shared catalog.
    constexpr unsigned order[]={1,3,2,0};
    return (code<<24)|((65535u-fit)<<8)|(((tone&4)|order[tone&3])<<4);
}
inline Word read(const Byte* p)noexcept{
    Word x;std::memcpy(&x,p,4);return x;
}
struct Glyph {
    Word start=0;
    int8_t x=0,y=0;
    Byte w=0,h=0;
};
struct Entry {
    Word key=0;
    unsigned count=0;
    std::array<Glyph,4> phase{};
};
// Binary interval model shared between the offline compiler and decoder.
// Probabilities are local to one size. No floating-point arithmetic.
struct Probability {
    uint16_t p=2048;
    Word split(Word low,Word high)const noexcept{
        return low+Word((uint64_t(high-low)*p)>>12);
    }
    void observe(unsigned bit)noexcept{
        p=uint16_t(bit?p-(p>>4):p+((4096-p)>>4));
    }
};
struct Reader {
    Word low=0,high=~Word{},code=0;
    const Byte *at,*end;
    bool valid=true;
    Reader(const Byte* src,size_t n):at(src),end(src+n){
        for(unsigned i=0;i<4;++i)code=(code<<8)|next();
    }
    Byte next()noexcept{
        if(at==end){valid=false;return 0;}
        return *at++;
    }
    unsigned bit(Probability& model,unsigned=0)noexcept{
        const Word mid=model.split(low,high);
        const auto b=unsigned(code>mid);
        if(b)low=mid+1;else high=mid;
        model.observe(b);
        while((low^high)<(1u<<24)){
            low<<=8;high=(high<<8)|255;code=(code<<8)|next();
        }
        return b;
    }
};
#ifdef RE_FONT_BUILD
struct Writer {
    Word low=0,high=~Word{};
    Bytes output;
    unsigned bit(Probability& model,unsigned b){
        auto mid=model.split(low,high);
        if(b)low=mid+1;else high=mid;
        model.observe(b);
        while((low^high)<(1u<<24)){
            output.push_back(Byte(high>>24));low<<=8;high=(high<<8)|255;
        }
        return b;
    }
    void finish(){for(int i=0;i<4;++i){output.push_back(Byte(low>>24));low<<=8;}}
};
struct Tile {int x=0,y=0,w=0,h=0;Bytes bytes;};
#endif
struct Prior {
    Glyph glyph;
    int fit,grid,phase,tone;
};
struct Model {
    Prior history[128];
    int previous=-1,stored=0;
    static int gray(const Byte* p,int w,int h,int x,int y){return x<0||x>=w||y<0||y>=h?0:p[y*w+x];}
    static int distance(int a){return a<0?-a:a;}

    Probability meta[6][256],part[5*256],solid[256],match[4][256],level[24][256];
    template<class IO> unsigned octet(IO& io,Probability* probability,unsigned value=0){
        unsigned tree=1;
        for(int shift=7;shift>=0;--shift)
            tree=2*tree+io.bit(probability[tree],(value>>shift)&1);
        return tree-256;
    }
    static unsigned zone(unsigned v)noexcept{
        return v==0?0:v==255?3:v<128?1:2;
    }
    template<class IO> void pixels(IO& io,Byte* out,const Glyph& glyph,Word key,int grid,int phase,const Byte* input=nullptr){
        const int code=key>>24,fit=65535-int((key>>8)&65535),tone=3-int((key>>4)&3);
        if(code!=previous){previous=code;stored=0;}
        // A nearby variant of the same letter predicts edge coverage.
        // Horizontal scaling is in Q16. Twelve positions cover the 1, 2,
        // 3 and 4-phase grids. Only the residual is coded, without loss.
        const Prior* best=nullptr;int cost=100000;
        for(int i=stored-1;i>=0;--i){
            const auto& old=history[i];
            const int trial=distance(old.fit-fit)+5400*distance(12*phase/grid-12*old.phase/old.grid)/12+240*distance(tone-old.tone);
            if(trial<cost&&trial<5401){best=&old;cost=trial;}
        }
        if(stored<128)history[stored++]={glyph,fit,grid,phase,tone};
        const Byte* earlier=best?out-glyph.start+best->glyph.start:nullptr;
        const int kind=!best?0:best->fit!=fit?1:best->phase!=phase?2:tone<best->tone?3:4;
        const Glyph ref=best?best->glyph:Glyph{};
        int shifts[256]{};
        if(best)for(int x=0;x<glyph.w;++x){
            shifts[x]=int(int64_t((x+glyph.x)*65536+32768-65536*phase/grid)*(best->fit-fit)/fit)
                +65536*best->phase/best->grid-65536*phase/grid;
        }
        const int w=glyph.w,h=glyph.h;
        for(int y=0;y<h;++y)for(int x=0;x<w;++x,++out){
            unsigned value=input?*input++:0;
            const unsigned l=x?out[-1]:0,t=y?out[-w]:0,
                           ul=x&&y?out[-w-1]:0,ur=y&&x+1<w?out[1-w]:0;
            const unsigned ctx=zone(l)*64+zone(t)*16+zone(ul)*4+zone(ur);
            int pred=0;
            if(best){
                const int v=y+glyph.y-ref.y;
                const int offset=shifts[x];
                const int u=x+glyph.x-ref.x+((offset+32768)>>16);
                const int dx=((offset+32768)&65535)-32768;
                pred=gray(earlier,ref.w,ref.h,u,v);
                if(dx){
                    const int left=gray(earlier,ref.w,ref.h,u-1,v);
                    const int right=gray(earlier,ref.w,ref.h,u+1,v);
                    pred=std::clamp(pred+((dx*(right-left)*13+524288)>>20),0,255);
                }
            }
            // Encode flat backgrounds and solid interiors first. Straight
            // edges often repeat the preceding pixel or row exactly.
            if(!io.bit(part[ctx+(best?256*(zone(pred)+1):0)],value>0&&value<255)){
                *out=Byte(io.bit(solid[ctx],value==255)*255);continue;
            }
            if(l>0&&l<255&&io.bit(match[0][ctx],value==l)){*out=Byte(l);continue;}
            if(t>0&&t<255&&io.bit(match[1][ctx],value==t)){*out=Byte(t);continue;}
            if(ul>0&&ul<255&&io.bit(match[2][ctx],value==ul)){*out=Byte(ul);continue;}
            if(ur>0&&ur<255&&io.bit(match[3][ctx],value==ur)){*out=Byte(ur);continue;}
            const auto index=kind?8+(kind-1)*4+(pred>235?3:pred>=128?2:pred>20?1:0):((l>=128?1:0)|(t>=128?2:0)|(ul>=128?4:0));
            *out=Byte(pred+octet(io,level[index],(value-pred)&255));
        }
    }
};
constexpr unsigned maxPages=64;
// RGP1 starts with two counts, then 12 bytes per panel size (pixel width,
// block offset, decoded length) and one sorted catalog shared by all sizes.
inline int slotFor(const Byte* data,size_t n,unsigned width)noexcept{
    if(!data||n<12||std::memcmp(data,"RGP1",4))return -1;
    const auto pages=read(data+4);
    if(!pages||pages>maxPages||n<12+pages*12)return -1;
    for(unsigned i=0;i<pages;++i)if(read(data+12+i*12)==width)return int(i);
    return -1;
}
struct Page {
    std::vector<Entry> cells;
    Bytes alpha;
    const Entry* lookup(Word key)const noexcept{
        auto p=std::lower_bound(cells.begin(),cells.end(),key,
            [](const Entry& item,Word k){return item.key<k;});
        return p!=cells.end()&&p->key==key?&*p:nullptr;
    }
    const Glyph* find(Word key,unsigned phase)const noexcept{
        auto* entry=lookup(key);
        return entry&&phase<entry->count&&entry->phase[phase].w?&entry->phase[phase]:nullptr;
    }
    bool load(const Byte* data,size_t n,unsigned width){
        const int slot=slotFor(data,n,width);if(slot<0)return false;
        const auto pages=read(data+4),count=read(data+8);
        const size_t header=12+size_t(pages)*12+size_t(count)*4;
        if(!count||count>1024||header>n)return false;
        const auto keys=data+12+pages*12;
        auto page=data+12+slot*12;
        const size_t from=read(page+4),to=(unsigned(slot+1)==pages?n:read(page+16)),size=read(page+8);
        if(from<header||to<=from||to>n||size>1024*1024||!size)return false;
        Reader io(data+from,to-from);
        Model model;
        alpha.resize(size);cells.resize(count);
        size_t used=0;
        for(unsigned k=0;k<count;++k){
            auto& e=cells[k];e.key=read(keys+4*k);
            if((e.key&15)||((e.key>>8)&65535)>32767||(k&&cells[k-1].key>=e.key))return false;
            const auto grid=model.octet(io,model.meta[0]);
            if(grid<1||grid>4)return false;
            e.count=grid;
            for(unsigned j=0;j<grid;++j){
                auto& g=e.phase[j];
                auto back=model.octet(io,model.meta[1]);
                if(back>0){
                    if(back>k||j>=cells[k-back].count)return false;
                    g=cells[k-back].phase[j];continue;
                }
                g.x=int8_t(model.octet(io,model.meta[2]));g.y=int8_t(model.octet(io,model.meta[3]));
                g.w=Byte(model.octet(io,model.meta[4]));g.h=Byte(model.octet(io,model.meta[5]));
                const auto bytes=size_t(g.w)*g.h;
                if(!bytes||used+bytes>size||!io.valid)return false;
                g.start=Word(used);model.pixels(io,alpha.data()+used,g,e.key,grid,j);
                used+=bytes;
            }
        }
        return io.valid&&used==size&&io.at==io.end;
    }
};
#ifdef RE_FONT_BUILD
using Table=std::map<uint16_t,std::map<Word,std::vector<Tile>>>;
inline Bytes compile(const Table& source){
    if(source.empty()||source.size()>maxPages)throw std::runtime_error("Invalid panel size count");
    const auto& catalog=source.begin()->second;
    Bytes result(12+12*source.size()+catalog.size()*4);
    auto put=[&](size_t o,Word x){std::memcpy(result.data()+o,&x,4);};
    std::memcpy(result.data(),"RGP1",4);put(4,Word(source.size()));put(8,Word(catalog.size()));
    size_t offset=12+12*source.size();
    for(const auto& pair:catalog){put(offset,pair.first);offset+=4;}
    size_t entry=12;
    for(const auto& [width,rows]:source){
        if(rows.size()!=catalog.size())throw std::runtime_error("Different glyph catalog");
        Writer io;
        Model model;
        Bytes decoded;
        unsigned i=0;
        using Key=std::tuple<int,int,int,int,unsigned,Bytes>;
        std::map<Key,unsigned> prior;
        for(const auto& [key,phases]:rows){
            if(!catalog.count(key)||phases.empty()||phases.size()>4)throw std::runtime_error("Invalid glyph");
            model.octet(io,model.meta[0],unsigned(phases.size()));
            unsigned j=0;
            for(auto& t:phases){
                if(t.w<=0||t.w>255||t.h<=0||t.h>255||t.bytes.size()!=size_t(t.w*t.h)||
                   t.x<-128||t.x>127||t.y<-128||t.y>127)throw std::runtime_error("Glyph out of range");
                auto p=prior.emplace(Key{t.x,t.y,t.w,t.h,j++,t.bytes},i).first;
                auto distance=i-p->second;p->second=i;
                if(model.octet(io,model.meta[1],distance<256?distance:0))continue;
                model.octet(io,model.meta[2],Byte(t.x));model.octet(io,model.meta[3],Byte(t.y));
                model.octet(io,model.meta[4],t.w);model.octet(io,model.meta[5],t.h);
                Glyph glyph{Word(decoded.size()),int8_t(t.x),int8_t(t.y),Byte(t.w),Byte(t.h)};
                decoded.resize(decoded.size()+t.bytes.size());
                model.pixels(io,decoded.data()+glyph.start,glyph,key,int(phases.size()),int(j)-1,t.bytes.data());
            }
            ++i;
        }
        io.finish();
        put(entry,width);put(entry+4,Word(result.size()));put(entry+8,Word(decoded.size()));entry+=12;
        result.insert(result.end(),io.output.begin(),io.output.end());
    }
    return result;
}
#endif
}
