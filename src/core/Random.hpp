#pragma once
#include "Parameters.hpp"
namespace sml {
// Both the legacy position clock and the continuous draw counter index
// the same uniform sequence without keeping an array of random values.
inline uint32_t mixBits(uint32_t x)noexcept{
    x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);
}
inline double uniform(int64_t tick,uint32_t seed)noexcept{
    auto index=uint64_t(tick);
    return mixBits(uint32_t(index)+uint32_t(index>>32)*0xc2b2ae35u+(seed+1)*0x9e3779b9u)/4294967295.;
}
// Measured with the output mapped to an otherwise idle parameter. These
// shapes operate on our original addressable seed sequence. No recording,
// external device or shared random state is needed at playback time.
namespace curves {
// The first half of Glider is even in x, the second is its reflection.
// Constrain the midpoint to 1/2. Fit one coefficient across independent
// frozen phase sweeps, excluding 100% where the source starts its next draw.
constexpr double p=.223215, a=2.*(1.+p),b=8.*p;
inline double first(double x)noexcept{const double t=x*x;return t*(a-b*t);}
inline double glide(double x)noexcept{return x<=.5?first(x):1.-first(1.-x);}
inline double inverse(double v)noexcept{
    const double y=std::clamp(std::min(v,1.-v),0.,.5);
    const double t=std::sqrt(2.*y/(a+std::sqrt(a*a-4.*b*y)));
    return v>.5?1.-t:t;
}
// Stray returns to the midpoint twice per cycle. Two adjacent random
// slopes control each half-cycle. The fitted basis vanishes at both ends
// and has zero slope at the far end, so segments meet without a kink.
struct Stray {
    double left,right;
    static constexpr double amplitude=.99;
    static double gradient(int64_t n,uint32_t seed)noexcept{
        return amplitude*(2.*uniform(n,seed)-1.);
    }
    static Stray segment(int64_t n,uint32_t seed)noexcept{
        return {gradient(n,seed),gradient(n+1,seed)};
    }
    static constexpr double polynomial(double u)noexcept{
        return 2.+u*(-.62142669+u*(-.91605426+u*(.68618578+u*(.37060550+
                           u*(-.17038332+u*(-.07887259+u*(.01643921+u*.00623409)))))));
    }
    static constexpr double basis(double x)noexcept{
        const double r=1.-x;
        return x*r*r*polynomial(2.*x-1.);
    }
    static double level(double z)noexcept{
        return .5+std::copysign(.5-first(std::max(0.,.5-std::abs(z))),z);
    }
    double index(double x)const noexcept{return left*basis(x)-right*basis(1.-x);}
    double value(double x)const noexcept{return level(index(x));}
};
}
// The free draw counter keeps evolving on FL loops, while the synchronized
// periodic curves follow transport phase.
inline double point(Wave wave,int64_t n,uint32_t seed)noexcept{
    const double x=uniform(n,seed);
    if(wave==Wave::Bin)return x>=.5?1.:0.;
    if(wave==Wave::Stray)
        return .30*x+.25*uniform(n-1,seed)+.20*uniform(n-2,seed)+
               .15*uniform(n-3,seed)+.10*uniform(n-4,seed);
    return x;
}
inline double quantize(double y,int steps)noexcept{
    return steps>0?std::round(std::clamp(y,0.,1.)*steps)/steps:y;
}
// Phase warp inferred independently from positive and negative control
// curves. Old projects retain the 1.7 Sine and Square phase convention.
inline double warp(const Config& c,double x)noexcept{
    if(c.bend==0.)return x;
    return c.bend>0.?std::pow(x,c.exponent):1.-std::pow(1.-x,c.exponent);
}
inline double oscillator(const Config& c,int64_t n,double x)noexcept{
    switch(c.wave){
        case Wave::Sine:
            if(c.legacyOrigin){
                if(c.bend==0.)return .5+.5*std::sin(2.*pi*x);
                x=x<.25?x+.75:x-.25;
            }
            return .5+.5*std::cos(2.*pi*warp(c,x));
        case Wave::Triangle:{
            x=warp(c,x);
            const double mid=.5+.46*c.skew;
            return x<mid?x/mid:(1.-x)/(1.-mid);
        }
        case Wave::Square:
            if(c.legacyOrigin)return c.bend==0.?(x<c.pulse?1.:0.):(1.-warp(c,1.-x)<c.pulse?1.:0.);
            return warp(c,x)>1.-c.pulse?1.:0.;
        case Wave::Up:case Wave::Down:{
            x=warp(c,x);
            double v=x;
            if(c.skew<0.)v=1.-std::pow(1.-x,1.-4.*c.skew);
            else if(c.skew>0.)v=std::pow(x,1.+4.*c.skew);
            return c.wave==Wave::Up?v:1.-v;
        }
        case Wave::Stray:{
            if(c.legacyOrigin)return point(c.wave,n,c.seed);
            const int half=x>=.5?1:0;
            return curves::Stray::segment(2*n+half,c.seed).value(2.*x-half);
        }
        case Wave::Glider:{
            const double a=uniform(n,c.seed),b=uniform(n+1,c.seed);
            if(!c.legacyOrigin)return a+(b-a)*curves::glide(x);
            return a+(b-a)*x*x*(3.-2.*x);
        }
        default:return point(c.wave,n,c.seed);
    }
}
inline double waveformValue(const Config& c,int64_t n,double x)noexcept{
    const double raw=oscillator(c,n,x);
    // Measured odd-count ties on the two zero crossings land on the
    // outgoing step. Relying on the last bit of cos(pi/2) reverses them.
    if((c.steps&1)&&c.wave==Wave::Sine&&std::abs(raw-.5)<1.e-14){
        if(c.legacyOrigin)x=x<.25?x+.75:x-.25;
        return (c.steps/2+(warp(c,x)>.5?1:0))/double(c.steps);
    }
    return quantize(raw,c.steps);
}
// One linear segment of the continuously interpolated jitter signal.
struct Ramp {
    double first=0,second=0,fraction=0;
    Ramp(const Config& c,double index)noexcept{
        if(!std::isfinite(index)||std::abs(index)>1.e16)index=0;
        auto n=int64_t(std::floor(index));
        fraction=index-std::floor(index);
        auto salt=c.seed^0xcd3210u;
        first=uniform(n,salt);
        second=uniform(n+1,salt);
    }
    double value(const Config& c)const noexcept{
        const double v=first*(1.-fraction)+second*fraction;
        return (2.*v-1.)*c.jitter*(2./3.);
    }
    double slope(const Config& c)const noexcept{
        return (second-first)*c.jitter*c.jitterHz()*(4./3.);
    }
};
inline double shape(const Config& c,double cycle,double seconds)noexcept{
    if(!std::isfinite(cycle)||std::abs(cycle)>1.e14)cycle=0;
    if(!std::isfinite(seconds)||std::abs(seconds)>1.e14)seconds=0;
    const double n=std::floor(cycle);
    double val=waveformValue(c,int64_t(n),cycle-n);
    if(c.jitter>0.)val+=Ramp(c,seconds*c.jitterHz()).value(c);
    return val;
}
inline double scale(const Config& c,double held)noexcept{
    double v=std::clamp(.5+.5*c.offset+(held-.5)*c.depth,0.,1.);
    return std::clamp(c.lo+(c.hi-c.lo)*v,0.,1.);
}
struct Filter {
    bool primed=false;double y=.5;
    double feed(double v,double tau,double dt)noexcept{
        if(!primed||tau<=0){y=v;primed=true;}
        else y+=(v-y)*(-std::expm1(-std::max(0.,dt)/tau));
        return y;
    }
    // Integrate a straight ramp analytically between controller ticks.
    void line(double start,double slope,double dt,double tau)noexcept{
        if(dt<=0.)return;
        const double move=-std::expm1(-dt/tau);
        y+=(start-y)*move+slope*(dt-tau*move);
    }
};
struct Motion {
    Filter filter;
    double cycle=0,seconds=0,origin=0,output=.5;
    uint32_t seen=0;
    bool ready=false,wasLocked=false,wasHolding=false;
    uint32_t oldSeed=0;
    int priorSteps=0;
    Wave oldWave=Wave::Random;
    int64_t serial=0;
    double level=.5,held=.5,jitterPosition=0,priorPhase=0,priorPeriod=0,priorBeat=0;

    // Integrate jitter up to the next draw. Split at its linear knots.
    // At 100 Hz a normal worker interval has at most one such knot.
    void integrate(const Config& c,double base,double dt)noexcept{
        if(dt<=0.)return;
        if(c.jitter<=0.){
            filter.feed(base,c.smooth,dt);return;
        }
        const double speed=c.jitterHz(),end=jitterPosition+dt*speed;
        for(int i=0;i<5&&jitterPosition<end;i++){
            const Ramp r(c,jitterPosition);
            const double next=std::min(std::floor(jitterPosition)+1.,end);
            filter.line(base+r.value(c),r.slope(c),(next-jitterPosition)/speed,c.smooth);
            jitterPosition=next;
        }
        jitterPosition=end;
    }
    double advance(const Config& c,double dt,double beat,double bpm,double bar,bool locked,
                   bool jump,uint32_t trigger,double loopBeats,double clockOffset,double loopStart)noexcept{
        const double period=c.beats(bar);
        const double hz=c.sync?bpm/(period*60.):c.rate;
        const bool restart=!locked&&trigger!=seen;
        const double prior=cycle+priorPhase;
        const bool wrapped=locked&&wasLocked&&loopBeats>0.&&priorBeat-beat>loopBeats*.5;
        // A small retreat can happen when the host changes buffer size
        // and our half-buffer advance switches off. Don't double-trigger.
        if(locked&&wasLocked&&!wrapped&&!jump&&beat<priorBeat&&priorBeat-beat<=.015*bpm/60.)
            beat=priorBeat;
        if(locked)cycle=beat/period;
        else if(!ready||restart)cycle=0.;
        else cycle+=dt*hz;
        if(!std::isfinite(cycle)||std::abs(cycle)>1.e14)cycle=0.;
        const double x=cycle+c.phase;
        const double bin=std::floor(x),lastBin=std::floor(prior);
        int64_t draws=0;
        if(oldWave!=c.wave){
            filter={};jitterPosition=0.;
        }
        if(!ready||c.seed!=oldSeed||oldWave!=c.wave){
            serial=int64_t(bin);
            filter.primed=false;
        }else{
            if(restart||(locked&&!wasLocked))draws=1;
            else if(c.phase!=priorPhase||(locked&&period!=priorPeriod)){
                // Moving a phase control must not fetch a distant indexed
                // pattern just because we're far into the song.
                draws=(x-bin<prior-lastBin);
            }else{
                double count=bin-lastBin;
                if(wrapped){
                    // Re-lock to the song grid every pass, but keep drawing.
                    // A partial cycle counts only if the phase rolls back.
                    // Do this on the projected wrap, not again when the
                    // host reports its following sample discontinuity.
                    count+=std::ceil(loopBeats/period-1.e-8);
                }else if(locked&&beat<priorBeat)count=1.;
                if(std::isfinite(count)&&count>0.&&count<1.e15)draws=int64_t(count);
            }
            if(serial>1000000000000000LL)serial=0;
            serial+=draws;
        }
        const bool discrete=stepped(c.wave,c.legacyOrigin);
        const double next=discrete?(draws||!filter.primed||c.steps!=priorSteps?waveformValue(c,serial,x-bin):level):
                                  waveformValue(c,serial,x-bin);
        if(!discrete||!filter.primed||c.smooth<=0.||dt>.04){
            jitterPosition+=dt*c.jitterHz();
            const double target=next+(c.jitter>0.?Ramp(c,jitterPosition).value(c):0.);
            filter.feed(target,c.smooth,dt);
        }else if(draws==0)integrate(c,level,dt);
        else{
            // Only the part *after* the crossing belongs to the new
            // target. Charging all of a quiet interval to it skips the
            // beginning of a short glide.
            const double span=hz>0.?1./hz:dt;
            const int64_t history=std::min<int64_t>(draws-1,16);
            // A partial period can be cut short by a loop. Its missing
            // time lies entirely at the wrap. A draw may have occurred
            // before it, exactly there, or afterwards. Projecting every
            // draw backwards on a regular grid overcharges the new level.
            const double width=wrapped?loopBeats/period:0.;
            const double omitted=wrapped?std::max(0.,std::ceil(width-1.e-8)-width)*span:0.;
            const double sinceWrap=wrapped?(beat-loopStart)*60./bpm:0.;
            const double tail=hz>0.?(x-bin)/hz:0.;
            const auto age=[&](int64_t n)noexcept{
                if(restart||(!wasLocked&&locked))return 0.;
                double secondsOld=tail+span*n;
                if(omitted>0.)secondsOld=std::min(secondsOld,std::max(sinceWrap,secondsOld-omitted));
                return std::clamp(secondsOld+clockOffset,0.,dt);
            };
            double elapsed=age(history);
            integrate(c,level,dt-elapsed);
            for(int64_t n=history;n>0;n--){
                const double newer=age(n-1);
                if(elapsed>newer)integrate(c,quantize(point(c.wave,serial-n,c.seed),c.steps),elapsed-newer);
                elapsed=newer;
            }
            integrate(c,next,elapsed);
        }
        if(!c.hold||!ready)held=filter.y;
        level=next;priorSteps=c.steps;ready=true;wasLocked=locked;seen=trigger;oldSeed=c.seed;oldWave=c.wave;
        priorBeat=beat;priorPeriod=period;priorPhase=c.phase;
        return output=scale(c,held);
    }
    double step(const Config& c,double elapsed,double beat,double bpm,double bar,
                bool locked,bool jump,uint32_t trigger,double loopBeats=0.,double clockOffset=0.,
                double loopStart=0.)noexcept{
        double dt=std::isfinite(elapsed)?std::clamp(elapsed,0.,1.e8):0.;
        if(c.evolving)return advance(c,dt,beat,bpm,bar,locked,jump,trigger,loopBeats,clockOffset,loopStart);
        // Legacy sessions use the original stationary per-position logic.
        const bool retrig=trigger!=seen;
        const bool holding=c.hold&&ready&&!retrig;
        if(holding){
            wasHolding=true;wasLocked=locked;
            return output=scale(c,filter.y);
        }
        if(!ready||retrig||jump||wasLocked!=locked){
            origin=retrig?beat:0.;
            if(!ready||retrig)cycle=0;
            if(locked)cycle=(beat-origin)/c.beats(bar);
            if(!ready||retrig||jump){
                seconds=locked&&!retrig?beat*60./bpm:0.;
                filter.primed=false;
            }
        }else if(wasHolding){
            if(locked)origin=beat-cycle*c.beats(bar);
        }else{
            if(locked)cycle=(beat-origin)/c.beats(bar);
            else cycle+=dt*c.hz(bpm,bar);
            seconds+=dt;
        }
        if(oldSeed!=c.seed)filter.primed=false;
        oldSeed=c.seed;seen=trigger;wasHolding=false;wasLocked=locked;ready=true;
        return output=scale(c,filter.feed(shape(c,cycle+c.phase,seconds),c.smooth,dt));
    }
};
}
