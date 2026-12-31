// Offline accuracy audit. No part of this slow reference enters the plug-in.
#include "../../core/StrayFilter.hpp"
#include <cstdio>
using namespace sml::curves;

struct Bisection {
    // A half-cycle has one turning point for opposing slopes, two for
    // matching slopes. Split it before inverting the quantization levels.
    static double peak(Stray c,double lo,double hi,bool rising)noexcept{
        for(int i=0;i<28;++i){
            const double x=(lo+hi)*.5;
            if((c.index(x+1.e-6)>c.index(x-1.e-6))==rising)lo=x;
            else hi=x;
        }
        return .5*(lo+hi);
    }
    static double response(Stray c,double start,double end,double tau,int levels,double gain)noexcept{
        const bool firstUp=c.left>=0.,twice=firstUp==(c.right>=0.);
        int prior=int(std::lround(c.value(start)*levels));
        double sum=(prior-.5*levels)*gain;
        auto to=[&](double stop){
            if(stop<=start)return;
            stop=std::min(stop,end);
            const int last=int(std::lround(c.value(stop)*levels));
            const int sign=last>prior?1:-1;
            while(prior!=last){
                const double target=inverse((prior+sign*.5)/levels)-.5;
                double lo=start,hi=stop;
                for(int j=0;j<50;++j){
                    const double m=.5*(lo+hi);
                    if((c.index(m)<target)==(sign>0))lo=m;
                    else hi=m;
                }
                const double passed=end-.5*(lo+hi);
                sum-=sign*std::expm1(-passed/tau);
                prior+=sign;
            }
            start=stop;
        };
        if(twice){
            if(start<.5)to(peak(c,0.,.5,firstUp));
            if(start<end&&end>.5)to(peak(c,.5,1.,!firstUp));
        }else to(peak(c,0.,1.,firstUp));
        to(end);
        return sum/levels;
    }
};

int main(){
    int checked=0;
    double peak=0.;
    for(double tau:{.00001,.001,.01,.08,.25,2.,8.,16.,160.}){
        for(int j=0;j<20000;++j){
            const int n=j+500,q=(j%24)+1;
            double a=sml::uniform(n,42),b=sml::uniform(n,43);
            if(a>b)std::swap(a,b);
            if(j%3==0)a=0.;
            if(j%13==0)b=1.;
            const double gain=-std::expm1(-(b-a)/tau);
            const Stray curve=Stray::segment(n,1842);
            StrayFilter fast;
            fast.configure(tau,q);
            const double got=fast.response(curve,a,b,tau,q,gain);
            const double exact=Bisection::response(curve,a,b,tau,q,gain);
            const double error=std::abs(got-exact);
            if(!(error<1./65536.)){
                std::fprintf(stderr,"Stray draw %d, Steps %d, tau %g, range %.9g..%.9g, difference %.9g\n",
                             n,q,tau,a,b,error);
                return 1;
            }
            peak=std::max(peak,error);++checked;
        }
    }
    std::printf("PASS  %d Stray segments, bisection maximum %.9g (%.3f controller steps)\n",checked,peak,peak*65536.);
}
