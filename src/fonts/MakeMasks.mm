// Offline compiler for the two Inter subsets. This optional step is run on
// macOS. The Windows build uses the resulting coverage data directly and
// never needs AppKit, CoreText, an installed font, or an external resource.
#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>
#include "../core/REStyle.hpp"
#define RE_FONT_BUILD
#include "GlyphPack.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <vector>

namespace {
using Bytes=std::vector<uint8_t>;
using Real=double;
enum Ink { Light, Dark, Muted, Text };
constexpr int W=192,H=192,left=24,baseline=132;
constexpr uint32_t tones[]={0xb5b5b5,0x191919,0xa0a0a0,0xdfdfdf};
struct Tile {
    int dx=0,dy=0,w=0,h=0;
    Bytes alpha;
    bool operator==(const Tile& b)const{
        return dx==b.dx&&dy==b.dy&&w==b.w&&h==b.h&&alpha==b.alpha;
    }
};
struct Cell {Tile tile;int phases;};
struct Key {
    uint64_t code;
    static Key make(int px,Real fit,Ink ink,bool bold,int ch){
        return {(uint64_t(px)<<32)|(uint64_t(std::lround(fit*65535.))<<16)|
                (uint64_t((bold?4:0)+ink)<<12)|(uint64_t(ch)<<4)};
    }
};
NSFont* openFont(bool bold){
    NSURL* url=[NSURL fileURLWithPath:bold?@"fonts/VocoUI-Bold.ttf":@"fonts/VocoUI-Regular.ttf"];
    auto source=CGDataProviderCreateWithURL((__bridge CFURLRef)url);
    auto face=source?CGFontCreateWithDataProvider(source):nullptr;
    if(source)CGDataProviderRelease(source);
    if(!face)throw std::runtime_error("Missing Inter font file");
    auto font=CTFontCreateWithGraphicsFont(face,bold?reui::titleSize:reui::textSize,nullptr,nullptr);
    CGFontRelease(face);return (__bridge_transfer NSFont*)font;
}
NSDictionary* style(NSFont* font,bool bold,Ink ink){
    const auto tone=tones[ink];
    const double v=double(tone&255)/255.;
    auto color=[NSColor colorWithSRGBRed:v green:v blue:v alpha:1.];
    return @{NSFontAttributeName:font,NSForegroundColorAttributeName:color,
             NSKernAttributeName:@(bold?reui::strongSpacing:reui::regularSpacing)};
}

struct Generator {
    std::map<uint64_t,Cell> cells;
    std::vector<uint8_t> image=Bytes(W*H*4);
    CGContextRef context=nullptr;
    NSFont *regular=openFont(false),*heavy=openFont(true);
    Generator(){
        auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        context=CGBitmapContextCreate(image.data(),W,H,8,W*4,space,kCGImageAlphaPremultipliedLast);
        CGColorSpaceRelease(space);
        if(!context)throw std::runtime_error("Cannot create glyph context");
        [NSGraphicsContext saveGraphicsState];
        NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithCGContext:context flipped:YES];
        CGContextTranslateCTM(context,0,H);CGContextScaleCTM(context,1.,-1.);
    }
    ~Generator(){[NSGraphicsContext restoreGraphicsState];CGContextRelease(context);}
    Tile sample(NSString* s,NSDictionary* attributes,Real sx,Real sy,Real phase){
        // Keep the origin away from cell boundaries when obtaining samples.
        // The runtime selects a cell from the actual fractional origin.
        auto* font=(NSFont*)attributes[NSFontAttributeName];
        CGContextClearRect(context,CGRectMake(0,0,W,H));
        CGContextSaveGState(context);
        CGContextTranslateCTM(context,left+phase,baseline+.375-std::round(font.ascender)*sy);
        CGContextScaleCTM(context,sx,sy);
        // Inter uses the lining form of math symbols before a numeral.
        // Let the shaper see a digit, retaining only the leading glyph.
        if([s isEqualToString:@"×"]||[s isEqualToString:@"+"]||[s isEqualToString:@"-"]){
            const double edge=[s sizeWithAttributes:attributes].width;
            CGContextClipToRect(context,CGRectMake(-4,-4,edge+4,36));
            s=[s stringByAppendingString:@"1"];
        }
        [s drawAtPoint:NSZeroPoint withAttributes:attributes];
        CGContextRestoreGState(context);CGContextFlush(context);
        int x0=W,x1=-1,y0=H,y1=-1;
        for(int y=0;y<H;++y)for(int x=0;x<W;++x)if(image[(y*W+x)*4+3]){
            x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);
        }
        if(x0<=0||x1>=W-1||y0<=0||y1>=H-1||x0>x1)throw std::runtime_error("Invalid glyph bounds");
        Tile out{x0-left,y0-baseline,x1-x0+1,y1-y0+1,{}};
        out.alpha.reserve(out.w*out.h);
        for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x)out.alpha.push_back(image[(y*W+x)*4+3]);
        return out;
    }
    int phaseCount(NSDictionary* attr,Real sx,Real sy){
        int n=0;Tile prior;
        for(int i=0;i<12;++i){
            auto t=sample(@"0",attr,sx,sy,(i+.5)/12.);
            if(!(t==prior)){++n;prior=std::move(t);}
        }
        if(n!=1&&n!=2&&n!=3&&n!=4)throw std::runtime_error("Unexpected placement grid");
        return n;
    }
    void group(int px,int py,NSString* letters,Real limit,Ink ink,bool bold,Real scale=1.){
        auto attributes=style(bold?heavy:regular,bold,ink);
        const double measured=[letters sizeWithAttributes:attributes].width;
        const double fit=limit>0&&measured>limit?limit/measured:scale;
        const double sx=fit*px/528.,sy=py/384.;
        int phases=0;
        for(NSUInteger i=0;i<letters.length;i++){
            unichar ch=[letters characterAtIndex:i];if(ch==' ')continue;
            const auto id=Key::make(px,fit,ink,bold,ch).code;
            if(cells.count(id))continue;
            if(!phases)phases=phaseCount(attributes,sx,sy);
            NSString* s=[NSString stringWithCharacters:&ch length:1];
            for(int phase=0;phase<phases;++phase){
                auto glyph=sample(s,attributes,sx,sy,(phase+.5)/phases);
                cells.emplace(id+phase,Cell{std::move(glyph),phases});
            }
        }
    }
    void addSize(int px,int py){
        for(auto ink:{Text,Dark}){
            group(px,py,@"RE RAND Tool",148,ink,true);
            group(px,py,@"ID Auto 0123456789.-%/Hz× Rate Depth Offset Phase Hold R",0,ink,false);
        }
        group(px,py,@"Stop Run Repeat Clear All",0,Dark,false);
        group(px,py,@"0123456789.+-%",0,Text,false);
        group(px,py,@"Repeat Jitter Smooth Skew Pulse Width",0,Light,false);
        for(auto ink:{Light,Muted}){
            group(px,py,@"0123456789.+-%Hz×HoldR Run Random Sine Square Up Down Bin Stray Glider Off",0,ink,false);
            group(px,py,@"Triangle",81,ink,false);
        }
        // Narrow range readouts and the widest five-digit seeds need
        // condensed figures. Advances use the actual continuous fit.
        for(auto ink:{Light,Muted,Text})for(int i=44;i<50;++i)
            group(px,py,@"0123456789.",0,ink,false,i/50.);
        group(px,py,@"Min",33,Light,false);group(px,py,@"Max",38,Light,false);
        group(px,py,@"Seed",40,Light,false);group(px,py,@"Waveform",88,Light,false);
        group(px,py,@"Shape",52,Light,false);group(px,py,@"Steps",48,Light,false);
    }
    void build(){
        std::map<int,int> sizes;
        for(int z:reui::zoomValues)for(int dpi:{96,120,144,168,192,216,240,264,288}){
            const int x=int(std::lround(reui::pointsAt(528,z)*dpi/96.));
            const int y=int(std::lround(reui::pointsAt(384,z)*dpi/96.));
            sizes.emplace(x,y);
        }
        for(auto [w,h]:sizes)@autoreleasepool{addSize(w,h);}
        std::printf("%zu panel sizes, %zu glyph masks\n",sizes.size(),cells.size());
    }
};
// Pack all sizes independently and verify each decoded glyph against the
// AppKit result, including baseline, dimensions and every alpha value.
void write(const std::map<uint64_t,Cell>& cells){
    namespace coverage=sml::win::coverage;
    coverage::Table sizes;
    for(const auto& [key,item]:cells){
        const auto px=uint16_t(key>>32);
        const auto id=coverage::keyFor((key>>4)&255,(key>>16)&65535,(key>>12)&15);
        auto& group=sizes[px][id];
        if(group.size()!=(key&15))throw std::runtime_error("Missing glyph phase");
        const auto& t=item.tile;
        group.push_back({t.dx,t.dy,t.w,t.h,t.alpha});
    }
    const auto packed=coverage::compile(sizes);
    for(const auto& [size,groups]:sizes){
        coverage::Page page;
        if(!page.load(packed.data(),packed.size(),size))throw std::runtime_error("Invalid font page");
        for(const auto& [key,phases]:groups)for(unsigned i=0;i<phases.size();++i){
            const auto& a=phases[i];
            const auto* g=page.find(key,i);
            if(!g||a.x!=g->x||a.y!=g->y||a.w!=g->w||a.h!=g->h||
               std::memcmp(a.bytes.data(),page.alpha.data()+g->start,a.bytes.size()))
                throw std::runtime_error("Lossless glyph comparison failed");
        }
    }
    FILE* f=fopen("fonts/InterMasks.bin","wb");
    if(!f)throw std::runtime_error("Cannot create font resource");
    const bool ok=fwrite(packed.data(),1,packed.size(),f)==packed.size();
    if(fclose(f)||!ok)throw std::runtime_error("Cannot write font resource");
    std::printf("%zu compressed bytes, all glyphs verified\n",packed.size());
}
}
int main(){
    @autoreleasepool{
        try{Generator generator;generator.build();write(generator.cells);}
        catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
    }
}
