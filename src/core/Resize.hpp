#pragma once
#include <algorithm>
#include <cmath>

namespace sml {
constexpr unsigned width=480,height=350;

// The drawing and hit-test coordinates never change. Only the native frame
// is measured in physical pixels (Windows) or logical points (macOS).
namespace zoom {
constexpr int minimum=384, normal=width, maximum=960;
constexpr int cornerX=462,cornerY=333;
constexpr int proportional(int w)noexcept{
    return int((static_cast<long long>(w)*height+width/2)/width);
}
inline int scaled(int w,double factor)noexcept{return int(std::lround(w*factor));}
inline int limit(double w,double factor=1.)noexcept{
    return int(std::lround(std::clamp(w,double(scaled(minimum,factor)),double(scaled(maximum,factor)))));
}
inline int fit(int current,double w,double h,double factor=1.)noexcept{
    // Keep an already constrained rect stable on the second pass. Use the
    // actively dragged edge when the host leaves the other edge untouched.
    if(w>0&&w<=maximum*4&&h==proportional(int(w)))return limit(w,factor);
    const double other=h*width/height;
    const double dx=std::abs(w-current),dy=std::abs(h-proportional(current))*width/height;
    return limit(dx>=dy?w:other,factor);
}
inline int drag(int initial,double dx,double dy)noexcept{
    const double vertical=dy*width/height;
    return int(std::lround(std::clamp(initial+(std::abs(dx)>=std::abs(vertical)?dx:vertical),1.,double(4*maximum))));
}
inline bool corner(double x,double y)noexcept{
    return x>=cornerX&&x<width&&y>=cornerY&&y<height;
}
}
// A weak connection, owned by the attached editor only. A request may be
// refused. Changing the child frame is always the job of IPlugView::onSize.
struct ResizeLink {
    void* token=nullptr;
    void (*request)(void*,int)=nullptr;
    void send(int physicalWidth)const{if(request)request(token,physicalWidth);}
    void reset()const{send(0);}
};
}
