#pragma once
#include "Random.hpp"
#include "StrayFilter.hpp"

namespace sml {
// Repeat indexes the random source by song position. No elapsed time from a
// prior pass is an input. Plain random draws need only the current index.
// Smoothed steps, continuous random curves and linear Jitter need the state
// of a one-pole filter at that position, even when the first tick is a seek.
struct RepeatCurve {
    enum class Shape { Step, Cubic, Line, Glide, Stray };
    struct Weights { double gain=0.,blend=0.; };
    Wave wave=Wave::Random;
    Shape shape=Shape::Step;
    uint32_t seed=0;
    int levels=0;
    double phase=0.,tau=0.; // both in periods of this source
    Weights full{};
    curves::StrayFilter stray;
    int64_t cached=-1;
    double boundary=0.;

    // Integrals of powers of u against the exponential response over
    // [0,1]. At short durations evaluate the series to avoid cancellation.
    static double moment(double x,int order)noexcept{
        double term=x/(order+1),sum=term;
        for(int i=2;i<=14;++i){
            term*=-x/(order+i);sum+=term;
            if(std::abs(term)<1.e-18)break;
        }
        return sum;
    }
    // Integral of the left quartic, or its reflection in the midpoint.
    Weights glidePart(double start,double length,bool reflect)const noexcept{
        const double x=length/tau,gain=-std::expm1(-x);
        const double s=reflect?1.-start:start,d=reflect?-1.:1.;
        const double l2=length*length,l3=l2*length;
        const double i1=x<.5?length*moment(x,1):length-tau*gain;
        const double i2=x<.5?l2*moment(x,2):l2-2.*tau*i1;
        const double i3=x<.5?l3*moment(x,3):l3-3.*tau*i2;
        const double i4=x<.5?l2*l2*moment(x,4):l2*l2-4.*tau*i3;
        const double m2=s*s*gain+2.*s*d*i1+i2;
        const double m4=s*s*s*s*gain+4.*s*s*s*d*i1+6.*s*s*i2+4.*s*d*i3+i4;
        const double v=curves::a*m2-curves::b*m4;
        return {gain,reflect?gain-v:v};
    }
    Weights weights(double start,double length)const noexcept{
        if(length<=0.)return {};
        if(shape==Shape::Glide){
            if(start>=.5||start+length<=.5)return glidePart(start,length,start>=.5);
            const auto left=glidePart(start,.5-start,false);
            const auto right=glidePart(.5,start+length-.5,true);
            return {left.gain*(1.-right.gain)+right.gain,left.blend*(1.-right.gain)+right.blend};
        }
        const double x=length/tau;
        const double gain=-std::expm1(-x);
        if(shape==Shape::Step||shape==Shape::Stray)return {gain,0.};
        const double i1=x<.5?length*moment(x,1):length-tau*gain;
        if(shape==Shape::Line)return {gain,start*gain+i1};
        const double len2=length*length,len3=len2*length;
        const double i2=x<.5?len2*moment(x,2):len2-2.*tau*i1;
        const double i3=x<.5?len3*moment(x,3):len3-3.*tau*i2;
        const double blend=start*start*(3.-2.*start)*gain+6.*start*(1.-start)*i1+
                           (3.-6.*start)*i2-2.*i3;
        return {gain,blend};
    }
    double sample(int64_t n)const noexcept{
        return shape==Shape::Line?uniform(n,seed):point(wave,n,seed);
    }
    double raw(int64_t n,double fraction)const noexcept{
        if(shape==Shape::Stray)return quantize(curves::Stray::segment(n,seed).value(fraction),levels);
        if(shape==Shape::Line){
            const double a=sample(n);
            return a+(sample(n+1)-a)*fraction;
        }
        const double a=sample(n);
        if(shape==Shape::Step)return quantize(a,levels);
        if(shape==Shape::Glide)return quantize(a+(sample(n+1)-a)*curves::glide(fraction),levels);
        return quantize(a+(sample(n+1)-a)*fraction*fraction*(3.-2.*fraction),levels);
    }
    double pass(int64_t n,double y,Weights k)const noexcept{
        const double a=sample(n);
        return y+(a-y)*k.gain+(shape==Shape::Step?0.:(sample(n+1)-a)*k.blend);
    }
    double section(int64_t n,double y,double begin,double length)const noexcept{
        return pass(n,y,begin==0.&&length==1.?full:weights(begin,length));
    }

    // A staircase response is affine in the incoming one-pole state. Compute
    // the expensive crossing times just once, for overlapping integrations.
    struct Staircase {
        double gain,base,extra;
        double apply(double y)const noexcept{return y+(base-y)*gain+extra;}
    };
    // Solve x*x*(3-2*x) = u for 0 <= x <= 1. Mirror the upper
    // half and factor out z = sqrt(2*u), so the derivative of the
    // transformed equation stays nonzero even at a flat endpoint.
    static double crossing(double u)noexcept{
        const double z=std::sqrt(2.*std::min(u,1.-u));
        // Fourth-degree Chebyshev interpolant of inverse(z*z/2)/z
        // followed by two Newton steps to reach double precision.
        double q=.40827736898713357+z*(.054118882422023+z*(.029679591891062+
                                   z*(-.017952363523387+z*.02580222300781)));
        for(int k=0;k<2;++k){
            const double x=z*q;
            q+=(.5-q*q*(3.-2.*x))/(6.*q*(1.-x));
        }
        return u>.5?1.-z*q:z*q;
    }
    Staircase staircase(int64_t index,double begin,double end)const noexcept{
        const double len=end-begin;
        const double gain=begin==0.&&end==1.?full.gain:-std::expm1(-len/tau);
        if(shape==Shape::Stray){
            const auto curve=curves::Stray::segment(index,seed);
            return {gain,.5,stray.response(curve,begin,end,tau,levels,gain)};
        }
        const double a=sample(index);
        if(shape==Shape::Step)return {gain,quantize(a,levels),0.};
        const double b=sample(index+1),d=b-a;
        auto level=[&](double x){return int(std::round(x*levels));};
        auto blend=[&](double x){return shape==Shape::Glide?curves::glide(x):x*x*(3.-2.*x);};
        const int first=level(begin==0.?a:a+d*blend(begin));
        const int last=level(end==1.?b:a+d*blend(end));
        const int sign=last>first?1:-1;
        const double base=double(first)/levels;
        if(first==last||d==0.)return {gain,base,0.};
        double extra=0.;
        for(int v=first;v!=last;v+=sign){
            const double cutoff=(v+.5*sign)/levels;
            const double u=std::clamp((cutoff-a)/d,0.,1.);
            const double at=shape==Shape::Glide?curves::inverse(u):crossing(u);
            const double dt=std::clamp(end-at,0.,len);
            extra-=std::expm1(-dt/tau);
        }
        return {gain,base,extra*sign/levels};
    }

    // Overlap four short blocks so a seek needs at most 1.25 times the
    // necessary warm-up. At each boundary the oldest alternate state has
    // integrated at least 18 time constants for Stray or 30 otherwise.
    // This removes periodic rebuilds without introducing an audio buffer.
    // The checkpoint also handles a short loop inside the current block.
    struct Stack {
        double current=0.;
        std::array<double,4> path{};
        void reset(double v){current=v;path.fill(v);}
        void feed(Staircase k){
            current=k.apply(current);
            for(auto& v:path)v=k.apply(v);
        }
        void rotate(double start){
            current=path[0];path={path[1],path[2],path[3],start};
        }
    } stack,checkpoint;
    int64_t blockOrigin=0;
    double steppedAt(int64_t n,double fraction)noexcept{
        const int64_t first=int64_t(phase);
        const double initial=phase-first;
        // For the new, twice-per-cycle Stray, four blocks cover at least
        // 18 time constants. Earlier input contributes < 1.53e-8.
        const double horizon=shape==Shape::Stray?4.5:7.5;
        const int64_t size=int64_t(std::min(2048.,std::ceil(horizon*tau)))+1;
        const int64_t anchor=first+(n-first)/size*size;
        if(cached>n&&anchor==blockOrigin){
            cached=blockOrigin;stack=checkpoint;
        }else if(cached<0||cached>n||cached<anchor-4*size){
            blockOrigin=cached=std::max(first,anchor-4*size);
            stack.reset(raw(cached,cached==first?initial:0.));
            checkpoint=stack;
        }
        while(cached<n){
            stack.feed(staircase(cached,cached==first?initial:0.,1.));
            if(++cached==blockOrigin+size){
                blockOrigin=cached;
                stack.rotate(raw(cached,0.));checkpoint=stack;
            }
        }
        const double begin=n==first?initial:0.;
        return fraction>begin?staircase(n,begin,fraction).apply(stack.current):stack.current;
    }

    // Fold four whole intervals into one update while reconstructing an
    // anchor. Passing the wave as a constant avoids testing it per draw.
    // y[n+1] = q*y[n] + (gain-blend)*a[n] + blend*a[n+1].
    template<Wave W>void warm(int64_t end)noexcept{
        const double q=1.-full.gain,q2=q*q,q4=q2*q2;
        const double left=full.gain-full.blend,shared=left+q*full.blend;
        double a=point(W,cached,seed);
        while(cached+4<=end){
            const double b=point(W,cached+1,seed),c=point(W,cached+2,seed);
            const double d=point(W,cached+3,seed),e=point(W,cached+4,seed);
            boundary=boundary*q4+(left*q2*q)*a+shared*(q2*b+q*c+d)+full.blend*e;
            cached+=4;a=e;
        }
    }
    double at(double position,double start,double smoothing,Wave form,uint32_t key,Shape type,int count=0)noexcept{
        if(levels!=count||wave!=form||type!=shape||key!=seed||phase!=start||tau!=smoothing){
            levels=count;wave=form;shape=type;seed=key;phase=start;tau=smoothing;
            cached=-1;
            if(tau>0.)full=weights(0.,1.);
            if(tau>0.&&shape==Shape::Stray)stray.configure(tau,levels);
        }
        auto n=int64_t(std::floor(position));
        if(tau<=0.)return raw(n,position-n);
        if(levels||shape==Shape::Stray)return steppedAt(n,position-n);

        // Anchor each fixed group independently. An ordinary sequential
        // read and a cold seek traverse *identical* boundaries, down to
        // rounding. History before 30 time constants is below 1e-13 and
        // never grows with the length of the project. No sample history.
        constexpr int64_t group=128;
        // Spread ordinary boundary work across different seeds instead of
        // making every instance rebuild on the same tick of a dense project.
        const int64_t shift=seed%group;
        const int64_t anchor=((n+shift)/group)*group-shift;
        const int64_t first=int64_t(phase);
        const double initial=phase-first;
        if(cached<0||cached>n||cached<anchor){
            const int64_t history=int64_t(std::min(4096.,std::ceil(30.*tau)))+1;
            cached=std::max(first,anchor-history);
            boundary=raw(cached,cached==first?initial:0.);
            if(cached==first&&initial>0.&&cached<anchor){
                boundary=section(cached,boundary,initial,1.-initial);
                ++cached;
            }
            if(anchor-cached>=4){
                if(wave==Wave::Bin)warm<Wave::Bin>(anchor);
                else if(wave==Wave::Stray)warm<Wave::Stray>(anchor);
                else warm<Wave::Random>(anchor);
            }
        }
        while(cached<n){
            const double begin=cached==first?initial:0.;
            boundary=section(cached,boundary,begin,1.-begin);
            ++cached;
        }
        const double begin=n==first?initial:0.;
        const double length=position-n-begin;
        return length>0.?section(n,boundary,begin,length):boundary;
    }
};


struct RepeatMotion {
    RepeatCurve main,noise;
    double step(Motion& m,const Config& c,double beat,double time,double bpm,double bar,double ppq,
                unsigned trigger)noexcept{
        const double period=c.beats(bar);
        const double hz=c.hz(bpm,bar);
        // Retain the existing half-tick rounding of sharp Sync boundaries,
        // without shifting the time used by continuous curves or Jitter.
        const double offset=c.sync&&c.smooth<=0.&&stepped(c.wave,c.legacyOrigin)?(.5+1.e-8)/ppq:0.;
        const double cycle=c.sync?(beat+offset)/period:time*hz;
        const double x=cycle+c.phase;
        const double speed=c.jitterHz(),noiseIndex=time*speed;
        using S=RepeatCurve::Shape;
        const bool stray=c.wave==Wave::Stray&&!c.legacyOrigin;
        const auto type=stray?S::Stray:c.wave==Wave::Glider?
                         (c.legacyOrigin?S::Cubic:S::Glide):S::Step;
        const double factor=stray?2.:1.;
        double raw=main.at(factor*x,factor*c.phase,factor*hz*c.smooth,c.wave,c.seed,type,c.steps);
        if(c.jitter>0.){
            const double v=noise.at(noiseIndex,0.,speed*c.smooth,Wave::Random,c.seed^0xcd3210u,
                                     RepeatCurve::Shape::Line);
            raw+=(2.*v-1.)*c.jitter*(2./3.);
        }
        // Hold explicitly freezes the visible value. The time-addressed
        // curve behind it continues so release goes to the current point.
        if(!c.hold||!m.ready)m.held=raw;
        // Seed the ordinary running state at this exact level so stopping
        // the transport or switching Repeat off needs no second generator.
        m.cycle=cycle;m.serial=int64_t(std::floor(x));m.jitterPosition=noiseIndex;
        m.level=waveformValue(c,m.serial,x-double(m.serial));m.filter={true,raw};
        m.ready=true;m.wasLocked=c.sync;m.seen=trigger;m.oldSeed=c.seed;m.oldWave=c.wave;m.priorSteps=c.steps;
        m.priorBeat=beat+offset;m.priorPeriod=period;m.priorPhase=c.phase;
        return m.output=scale(c,m.held);
    }
};
}

