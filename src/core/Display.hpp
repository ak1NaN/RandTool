#pragma once
#include "Scope.hpp"

namespace sml::display {
constexpr Id controls[]={Rate,Depth,Offset,Phase,Jitter,Smooth,Minimum,Maximum};
constexpr double rates[]={0.,.01,.025,.05,.1,.125,.2,.25,.35,.5,.75,1.,1.5,2.,3.,4.,5.,8.,10.,15.,20.,30.,40.};
constexpr int rateCount=sizeof(rates)/sizeof(rates[0]);
struct Box {
    int x,y,w,h;
    bool contains(int px,int py)const noexcept{return x<=px&&px<x+w&&y<=py&&py<y+h;}
};
// Keep the light compact, but give it a comfortable click target on both hosts.
constexpr Box power{4,2,30,29};
constexpr unsigned bypassGray=0x84878c;
constexpr Box dials[]={{15,247,96,98},{172,247,90,98},{265,247,92,98},{371,248,94,54},
                       {150,187,109,50},{311,187,119,50},{191,43,92,31},{285,43,95,31}};
constexpr int dialCount=sizeof(dials)/sizeof(dials[0]);
constexpr Id control(int index,const Config& c)noexcept{return index==0&&c.sync?Division:controls[index];}
template<class F>void preview(const Config& c,double hz,F vertex){
    constexpr int points=924;
    const double cycles=hasSeed(c.wave)?6.:2.;
    const double dt=cycles/(std::max(.01,hz)*points);
    Filter filter;int prior=-1;bool skipped=false;
    for(int i=c.smooth>0.?-points:0;i<=points;++i){
        double f=double(i)/points;
        double cycle=hz>0?f*(cycles-1.e-6):0.;
        double raw=shape(c,cycle+c.phase,dt*i);
        int v=Scope::level(scale(c,filter.feed(raw,c.smooth,dt)));
        if(i<0)continue;
        if(prior==v&&i<points){skipped=true;continue;}
        if(prior>=0&&v!=prior){
            if(c.smooth==0&&hardEdges(c.wave))vertex(f,prior);
            else if(skipped)vertex(f-1./points,prior);
        }
        vertex(f,v);
        prior=v;skipped=false;
    }
}
}
