#pragma once
// Small device-space rasterizer for the panel. Keep AA consistent at fractional
// zooms even when the host has no accelerated drawing context. The scrolling
// trace draws directly over the cleared plot. No supersampled frame buffer.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace sml::win {
struct XY {double x,y;};
struct IBox {int x0,y0,x1,y1;};
struct Raster {
    uint32_t* dst;
    int stride;
    double sx,sy;
    IBox clip;
    Raster(uint32_t* p,int w,int h,double canvasW,double canvasH)noexcept:
        dst(p),stride(w),sx(w/canvasW),sy(h/canvasH),clip{0,0,w,h}{}
    IBox bounds(double x,double y,double r,double b)const noexcept{
        return {std::max(clip.x0,int(std::floor(x))),std::max(clip.y0,int(std::floor(y))),
                std::min(clip.x1,int(std::ceil(r))),std::min(clip.y1,int(std::ceil(b)))};
    }
    static inline void blend(uint32_t& dst,uint32_t ink,double coverage)noexcept{
        if(coverage<=0)return;
        if(coverage>=1.){dst=ink|0xff000000u;return;}
        constexpr uint32_t rb=0x00ff00ffu;
        const unsigned a=unsigned(coverage*256.+.5),b=256-a;
        const uint32_t redBlue=((ink&rb)*a+(dst&rb)*b+0x800080u)>>8;
        const uint32_t alphaGreen=((((ink>>8)&255u)|0xff0000u)*a+((dst>>8)&rb)*b+0x800080u)>>8;
        dst=(redBlue&rb)|((alphaGreen&rb)<<8);
    }
    void box(Rect rect,Color c)noexcept{
        const double l=sx*rect.x,r=sx*(rect.x+rect.w),t=sy*rect.y,b=sy*(rect.y+rect.h);
        const auto a=bounds(l,t,r,b);
        if(a.x0>=a.x1||a.y0>=a.y1)return;
        for(int y=a.y0;y<a.y1;y++){
            const double alpha=std::min(y+1.,b)-std::max(double(y),t);
            auto* row=dst+y*stride;
            if(a.x1-a.x0>2&&alpha>=1.){
                std::fill(row+a.x0+1,row+a.x1-1,c|0xff000000u);
                blend(row[a.x0],c,a.x0+1.-l);
                blend(row[a.x1-1],c,r-a.x1+1.);
            }else for(int x=a.x0;x<a.x1;x++)
                blend(row[x],c,alpha*(std::min(x+1.,r)-std::max(double(x),l)));
        }
    }
    void rounded(Box b,Color c,double radius=4)noexcept{
        double x0=sx*b.x,x1=sx*(b.x+b.w),y0=sy*b.y,y1=sy*(b.y+b.h),r=sx*radius;
        auto a=bounds(x0,y0,x1,y1);
        for(int y=a.y0;y<a.y1;++y){
            double dy=std::max(y0+r-y-.5,y+.5-y1+r);
            auto* row=dst+y*stride;
            for(int x=a.x0;x<a.x1;++x){
                double dx=std::max(x0+r-x-.5,x+.5-x1+r);
                double d=std::min(dx,dy)<=0?std::max(dx,dy):std::sqrt(dx*dx+dy*dy);
                blend(row[x],c,r+.5-d);
            }
        }
    }
    void dot(double x,double y,double radius,Color c)noexcept{
        const double cx=x*sx,cy=y*sy,r=radius*sx;
        auto a=bounds(cx-r,cy-r,cx+r,cy+r);
        for(int j=a.y0;j<a.y1;j++){
            const double dy=j+.5-cy;
            for(int i=a.x0;i<a.x1;i++){
                const double dx=i+.5-cx;
                blend(dst[j*stride+i],c,r+.5-std::sqrt(dx*dx+dy*dy));
            }
        }
    }
    // Bound the horizontal span at each row, so steep traces do not cost
    // time proportional to the area of their full bounding boxes.
    void line(double x,double y,double x2,double y2,Color c,double thickness=2.,bool round=false)noexcept{
        if(!round&&y==y2){box({std::min(x,x2),y-thickness*.5,std::abs(x2-x),thickness},c);return;}
        if(!round&&x==x2){box({x-thickness*.5,std::min(y,y2),thickness,std::abs(y2-y)},c);return;}
        if(y2<y){std::swap(x,x2);std::swap(y,y2);}
        x*=sx;x2*=sx;y*=sy;y2*=sy;
        const double radius=thickness*.5*sx,r=radius+.5,dx=x2-x,dy=y2-y;
        const double len=std::sqrt(dx*dx+dy*dy);
        if(len<1.e-8)return;
        const double u=dx/len,v=dy/len;
        const double k=dy>0?dx/dy:0.;
        auto b=bounds(std::min(x,x2)-r,y-r,std::max(x,x2)+r,y2+r);
        for(int j=b.y0;j<b.y1;j++){
            const double py=j+.5-y;
            int first=b.x0,last=b.x1;
            if(dy>2*r){
                const double s=x+std::clamp(py-r,0.,dy)*k,t=x+std::clamp(py+r,0.,dy)*k;
                first=std::max(first,int(std::floor(std::min(s,t)-r)));
                last=std::min(last,int(std::ceil(std::max(s,t)+r)));
            }
            auto* row=dst+j*stride;
            for(int i=first;i<last;i++){
                const double px=i+.5-x;
                const double along=px*u+py*v,perp=std::abs(px*v-py*u);
                const double outside=std::max(-along,along-len);
                if(outside<=0)blend(row[i],c,r-perp);
                else if(round)blend(row[i],c,r-std::sqrt(perp*perp+outside*outside));
                else blend(row[i],c,std::min(r-perp,.5-outside));
            }
        }
    }
    void frame(Rect b,Color c,double w){
        line(b.x,b.y,b.x+b.w,b.y,c,w);line(b.x,b.y+b.h,b.x+b.w,b.y+b.h,c,w);
        line(b.x,b.y-w*.5,b.x,b.y+b.h+w*.5,c,w);line(b.x+b.w,b.y-w*.5,b.x+b.w,b.y+b.h+w*.5,c,w);
    }

    // Signed area covers both filled outlines and the counters inside glyphs.
    // The scratch region is at most one glyph, one dial arc, or one icon.
    struct Area {
        Raster& out;
        IBox b;
        int span;
        std::vector<float>& data;
        Area(Raster& r,double x,double y,double right,double bottom):
            out(r),b(r.bounds(x-1.,y-1.,right+1.,bottom+1.)),span(std::max(0,b.x1-b.x0+1)),data(r.coverage){
            data.assign(size_t(span)*std::max(0,b.y1-b.y0),0.f);
        }
        void edge(XY p,XY q)noexcept{
            if(p.y==q.y||data.empty())return;
            double sign=1.;
            if(p.y>q.y){std::swap(p,q);sign=-1.;}
            const double dx=(q.x-p.x)/(q.y-p.y);
            const int stop=std::min(b.y1,int(std::ceil(q.y)));
            for(int j=std::max(b.y0,int(std::floor(p.y)));j<stop;++j){
                const double y0=std::max(p.y,double(j)),y1=std::min(q.y,j+1.);
                double l=p.x+(y0-p.y)*dx,r=p.x+(y1-p.y)*dx;
                if(l>r)std::swap(l,r);
                const double h=sign*(y1-y0);
                auto* row=data.data()+size_t(j-b.y0)*span;
                const auto add=[&](int i,double height,double x){
                    if(i<b.x0){row[0]+=float(height);return;}
                    if(i>=b.x1)return;
                    row[i-b.x0]+=float(height*(1.-x));row[i-b.x0+1]+=float(height*x);
                };
                int a=int(std::floor(l));
                if(r<=a+1.)add(a,h,(l+r)*.5-a);
                else{
                    const double m=h/(r-l);
                    for(;a<r;++a){
                        double a0=std::max(l,double(a)),a1=std::min(r,a+1.);
                        add(a,m*(a1-a0),(a0+a1)*.5-a);
                    }
                }
            }
        }
        void fill(Color ink,double weight=1.)noexcept{
            if(data.empty())return;
            for(int j=b.y0;j<b.y1;++j){
                float sum=0;
                auto* row=data.data()+size_t(j-b.y0)*span;
                for(int i=b.x0;i<b.x1;++i){
                    sum+=row[i-b.x0];blend(out.dst[j*out.stride+i],ink,std::abs(sum)*weight);
                }
            }
        }
    };
    std::vector<float> coverage;
    void triangle(XY a,XY b,XY c,Color color){
        a={a.x*sx,a.y*sy};b={b.x*sx,b.y*sy};c={c.x*sx,c.y*sy};
        Area ink(*this,std::min({a.x,b.x,c.x}),std::min({a.y,b.y,c.y}),
                 std::max({a.x,b.x,c.x}),std::max({a.y,b.y,c.y}));
        ink.edge(a,b);ink.edge(b,c);ink.edge(c,a);ink.fill(color);
    }
    void tri(double x,double y,double w,double h,Color c){
        triangle({x-w*.5,y},{x+w*.5,y},{x,y+h},c);
    }
    void arc(double x,double y,double radius,double a,double b,Color ink,double thickness=4){
        if(b<=a+.0001)return;
        double r=radius+thickness*.5,inner=radius-thickness*.5;
        Area shape(*this,(x-r)*sx,(y-r)*sy,(x+r)*sx,(y+r)*sy);
        const int n=std::max(2,int(std::ceil((b-a)*std::sqrt(r*sx*2.))));
        XY last{},inside{};
        for(int i=0;i<=n;i++){
            double angle=a+(b-a)*i/n,cs=std::cos(angle),sn=std::sin(angle);
            XY p{(x+r*cs)*sx,(y+r*sn)*sy},q{(x+inner*cs)*sx,(y+inner*sn)*sy};
            if(!i)shape.edge(q,p);
            else {shape.edge(last,p);shape.edge(q,inside);}
            last=p;inside=q;
        }
        shape.edge(last,inside);shape.fill(ink);
    }
};
}
