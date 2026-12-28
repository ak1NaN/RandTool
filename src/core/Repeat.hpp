#pragma once
#include "Random.hpp"

namespace sml {
// Repeat indexes the random source by song position. No elapsed time from a
// prior pass is an input. Plain random draws need only the current index.
// Smoothed steps, cubic Glider and linear Jitter additionally need the state
// of a one-pole filter at that position, even when the first tick is a seek.
struct RepeatCurve {
    enum class Shape { Step, Cubic, Line };
    struct Weights { double gain=0.,blend=0.; };
    Wave wave=Wave::Random;
    Shape shape=Shape::Step;
    uint32_t seed=0;
    double phase=0.,tau=0.; // both in periods of this source
    Weights full{};
    int64_t cached=-1;
    double boundary=0.;

    // Integrals of u, u^2 and u^3 against the exponential response over
    // [0,1]. At short durations evaluate the series to avoid cancellation.
    static double moment(double x,int order)noexcept{
        double term=x/(order+1),sum=term;
        for(int i=2;i<=14;++i){
            term*=-x/(order+i);sum+=term;
            if(std::abs(term)<1.e-18)break;
        }
        return sum;
    }
    Weights weights(double start,double length)const noexcept{
        if(length<=0.)return {};
        const double x=length/tau;
        const double gain=-std::expm1(-x);
        if(shape==Shape::Step)return {gain,0.};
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
        if(shape==Shape::Line){
            const double a=sample(n);
            return a+(sample(n+1)-a)*fraction;
        }
        const double a=sample(n);
        if(shape==Shape::Step)return a;
        return a+(sample(n+1)-a)*fraction*fraction*(3.-2.*fraction);
    }
    double pass(int64_t n,double y,Weights k)const noexcept{
        const double a=sample(n);
        return y+(a-y)*k.gain+(shape==Shape::Step?0.:(sample(n+1)-a)*k.blend);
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
    double at(double position,double start,double smoothing,Wave form,uint32_t key,Shape type)noexcept{
        if(wave!=form||type!=shape||key!=seed||phase!=start||tau!=smoothing){
            wave=form;shape=type;seed=key;phase=start;tau=smoothing;
            cached=-1;
            if(tau>0.)full=weights(0.,1.);
        }
        auto n=int64_t(std::floor(position));
        if(tau<=0.)return raw(n,position-n);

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
                boundary=pass(cached,boundary,weights(initial,1.-initial));
                ++cached;
            }
            if(anchor-cached>=4){
                if(wave==Wave::Bin)warm<Wave::Bin>(anchor);
                else if(wave==Wave::Stray)warm<Wave::Stray>(anchor);
                else warm<Wave::Random>(anchor);
            }
        }
        while(cached<n){
            const auto k=cached==first&&initial>0.?weights(initial,1.-initial):full;
            boundary=pass(cached,boundary,k);
            ++cached;
        }
        const double begin=n==first?initial:0.;
        const double length=position-n-begin;
        return length>0.?pass(n,boundary,weights(begin,length)):boundary;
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
        const double offset=c.sync&&c.smooth<=0.&&stepped(c.wave)?(.5+1.e-8)/ppq:0.;
        const double cycle=c.sync?(beat+offset)/period:time*hz;
        const double x=cycle+c.phase;
        const double speed=c.jitterHz(),noiseIndex=time*speed;
        double raw=main.at(x,c.phase,hz*c.smooth,c.wave,c.seed,c.wave==Wave::Glider?
                            RepeatCurve::Shape::Cubic:RepeatCurve::Shape::Step);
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
        m.ready=true;m.wasLocked=c.sync;m.seen=trigger;m.oldSeed=c.seed;m.oldWave=c.wave;
        m.priorBeat=beat+offset;m.priorPeriod=period;m.priorPhase=c.phase;
        return m.output=scale(c,m.held);
    }
};
}

