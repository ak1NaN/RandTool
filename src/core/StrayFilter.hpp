#pragma once
#include "Random.hpp"

namespace sml::curves {
// Integrate a single half-period for a position-indexed Stray oscillator.
// No heap storage, no autoregressive random source and no audio history.
struct StrayFilter {
    // Positive abscissas and weights of the 24-point Gauss-Legendre rule.
    static constexpr double nodes[]={
        .06405689286260563,.1911188674736163,.3150426796961634,.4337935076260451,
        .5454214713888396,.6480936519369755,.7401241915785544,.8200019859739029,
        .8864155270044011,.9382745520027328,.9747285559713095,.9951872199970213};
    static constexpr double weights[]={
        .1279381953467523,.1258374563468285,.1216704729278035,.1155056680537257,
        .1074442701159657,.09761865210411409,.08619016153195343,.07334648141108027,
        .05929858491543653,.04427743881741942,.02853138862893368,.01234122979998678};
    static constexpr int order=24;
    std::array<double,order> table{};
    void configure(double tau,int levels)noexcept{
        if(levels){
            for(int i=0;i<levels;++i)table[i]=inverse((i+.5)/levels)-.5;
        }else if(tau*32.>=1.){
            for(int i=0;i<order;++i){
                const auto t=.5*(1.+(i&1?nodes[i/2]:-nodes[i/2]));
                table[i]=(.5/tau)*weights[i/2]*std::exp((t-1.)/tau);
            }
        }
    }
    double smooth(Stray curve,double start,double end,double tau)const noexcept{
        if(start==0.&&end==1.&&tau*32.>=1.){
            // Full intervals dominate long seeks. Both the interpolation
            // basis and the exponential weights are constant across them.
            static constexpr auto basis=[]{
                std::array<double,order> values{};
                for(int i=0;i<order;i++)
                    values[i]=Stray::basis(.5*(1.+(i&1?nodes[i/2]:-nodes[i/2])));
                return values;
            }();
            double result=0.;
            for(int i=0;i<order;++i){
                const auto z=curve.left*basis[i]-curve.right*basis[i^1];
                result+=table[i]*(Stray::level(z)-.5);
            }
            return result;
        }
        // Avoid spending any work under the negligible exp(-32) tail.
        const double length=std::min(end-start,32.*tau)*.5;
        double result=0.;
        for(int i=0;i<order;++i){
            const double dt=length*(1.+(i&1?nodes[i/2]:-nodes[i/2]));
            result+=weights[i/2]*std::exp(-dt/tau)*(curve.value(end-dt)-.5);
        }
        return result*(length/tau);
    }
    static double tap(double dt)noexcept{
        return dt<.012?dt*(1.-.5*dt*(1.-dt/3.*(1.-.25*dt))):-std::expm1(-dt);
    }
    // For odd step counts the centre is a threshold. Both endpoints
    // are exactly on it. Factor out x*(1-x) to find the interior root
    // independently of those endpoints, even with a nearly flat slope.
    static double centre(Stray c,double start,double end,double tau,double gain)noexcept{
        const bool high=c.left>0.;
        if(high!=(c.right>0.))return high?gain:0.;
        if(c.left==0.&&c.right==0.)return gain;
        static constexpr int n=256;
        static constexpr auto roots=[]{
            std::array<double,n+1> v{};
            v[n]=1.;
            for(int i=1;i<=n/2;++i){
                double l=0.,r=.5;
                for(int j=0;j<36;++j){
                    const double x=.5*(l+r),u=2.*x-1.;
                    if(i*(1.-x)*Stray::polynomial(u)>(n-i)*x*Stray::polynomial(-u))l=x;
                    else r=x;
                }
                v[i]=.5*(l+r);
                v[n-i]=1.-v[i];
            }
            return v;
        }();
        const double ratio=n*c.left/(c.left+c.right);
        const int k=std::clamp(int(ratio)-1,0,n-3);
        const double t=ratio-k,a=roots[k],b=roots[k+1],d=roots[k+2],e=roots[k+3];
        double x=a+t*((b-a)+(t-1.)*(.5*(d-2.*b+a)+(t-2.)*(e-3.*d+3.*b-a)/6.));
        if(tau<.01&&std::abs(x-end)<24.*tau){
            auto residual=[&](double v){
                return c.left*(1.-v)*Stray::polynomial(2.*v-1.)-c.right*v*Stray::polynomial(1.-2.*v);
            };
            const double v=residual(x);
            const double slope=(residual(x+1.e-6)-v)*1.e6;
            if(slope!=0.)x-=v/slope;
        }
        const double remaining=x>=end?0.:x<=start?gain:tap((end-x)/tau);
        return high?gain-remaining:remaining;
    }
    // Use fixed interpolation knots for both a full segment and a prefix
    // of that segment. Split each quadratic at an interior turning point.
    // This also detects a very short step with both ends in the same level.
    static constexpr int grid=24;
    double response(Stray c,double start,double end,double tau,int levels,double gain)const noexcept{
        if(!levels)return smooth(c,start,end,tau);
        const bool odd=(levels&1)!=0;
        const double mid=odd?centre(c,start,end,tau,gain):0.;
        if(levels==1)return mid-.5*gain;
        static constexpr auto phi=[]{
            std::array<double,2*grid+1> v{};
            for(int i=0;i<=2*grid;++i)v[i]=Stray::basis(double(i)/(2*grid));
            return v;
        }();
        const auto index=[&](int i){return c.left*phi[i]-c.right*phi[2*grid-i];};
        const auto level=[&](double z){
            const int q=int(Stray::level(z)*levels+.5);
            return q-int(odd&&q>levels/2);
        };
        // History outside this tail contributes less than 1.3e-14.
        start=std::max(start,end-32.*tau);
        const int from=std::min(grid-1,int(start*grid));
        const int to=std::min(grid,int(std::ceil(end*grid)));
        double v0=index(from*2);
        int prior=level(v0);
        const double inv=1./(grid*tau);
        double sum=0.;
        for(int i=from;i<to;++i){
            const double middle=index(2*i+1),v1=index(2*i+2);
            const double a=2.*(v0+v1-2.*middle),b=v1-v0-a;
            const double lo=i==from?start*grid-i:0.,hi=i+1==to?end*grid-i:1.;
            if(i==from){
                if(lo>0.)prior=level(c.index(start));
                sum=(prior-.5*levels)*gain+mid;
            }
            const auto apply=[&](int next){
                if(prior==next)return;
                const int dir=next>prior?1:-1;
                do{
                    const int cutoff=dir>0?prior:prior-1;
                    const double target=table[cutoff+int(odd&&cutoff>=levels/2)];
                    const double y=target-v0;
                    const double root=dir*std::sqrt(std::max(0.,b*b+4.*a*y));
                    const double t=b*dir>=0.&&b+root!=0.?2.*y/(b+root):
                                   a==0.?lo:(root-b)/(2.*a);
                    // Refine for short time constants. Near a turn the
                    // inverse is ill-conditioned, so bound each correction.
                    double crossing=std::clamp(t,lo,hi);
                    if(tau<8.||dir*root<.002){
                        const int iterations=dir*root<.002?3:tau<.02?2:1;
                        for(int j=0;j<iterations;++j){
                            const double slope=2.*a*crossing+b;
                            if(slope*dir<1.e-10)break;
                            const double diff=c.index((i+crossing)/grid)-target;
                            crossing=std::clamp(crossing-diff/slope,lo,hi);
                        }
                    }
                    const double delta=std::max(0.,(end*grid-i-crossing)*inv);
                    sum+=dir*tap(delta);prior+=dir;
                }while(prior!=next);
            };
            if(b*(2.*a+b)<0.){
                const double peak=-.5*b/a;
                if(peak>lo&&peak<hi)apply(level(c.index((i+peak)/grid)));
            }
            apply(level(hi<1.?c.index(end):v1));v0=v1;
        }
        return sum/levels;
    }
};
}
