#pragma once
#include "Scope.hpp"

namespace sml::display {
constexpr Id controls[]={Rate,Depth,Offset,Phase,Jitter,Smooth,Minimum,Maximum,WaveShape,Steps};
struct Box {
    int x,y,w,h;
    bool contains(int px,int py)const noexcept{return x<=px&&px<x+w&&y<=py&&py<y+h;}
};
// Shared geometry for painting, interaction and accessibility.
constexpr Box power{4,4,36,34},title{40,4,384,34},open{424,4,32,34},save{456,4,32,34},menu{488,4,36,34};
constexpr Box dials[]={{16,272,110,101},{202,272,92,101},{296,272,92,101},{409,277,88,55},
                       {324,208,88,56},{416,208,94,56},{81,50,102,34},{183,50,107,34},
                       {137,208,91,56},{231,208,89,56}};
constexpr Box phaseField{409,304,86,26};
constexpr bool editable(Id id,Wave w){
    return id==WaveShape?hasShape(w):id==Steps?hasSteps(w):true;
}
constexpr int dialCount=sizeof(dials)/sizeof(dials[0]);
constexpr Id control(int index,const Config& c)noexcept{return index==0&&c.sync?Division:controls[index];}
template<class F>void preview(const Config& c,double hz,F vertex){
    constexpr int points=924;
    const double cycles=std::max(0.,hz)*Scope::seconds;
    constexpr double dt=Scope::seconds/points;
    Filter filter;int prior=-1;bool skipped=false;
    for(int i=c.smooth>0.?-points:0;i<=points;++i){
        double f=double(i)/points;
        double cycle=f*cycles;
        double raw=shape(c,cycle+c.phase,dt*i);
        int v=Scope::level(scale(c,filter.feed(raw,c.smooth,dt)));
        if(i<0)continue;
        if(prior==v&&i<points){skipped=true;continue;}
        if(prior>=0&&v!=prior){
            if(c.smooth==0&&(hardEdges(c.wave,c.legacyOrigin)||c.steps>0))vertex(f,prior);
            else if(skipped)vertex(f-1./points,prior);
        }
        vertex(f,v);
        prior=v;skipped=false;
    }
}
}
