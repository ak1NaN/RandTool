#include "../Random.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
using namespace sml;

static void closeValue(double got,double wanted,double tolerance=1.e-10){
    if(std::abs(got-wanted)>tolerance||!std::isfinite(got))
        std::fprintf(stderr,"observed %.14f expected %.14f\n",got,wanted);
    assert(std::isfinite(got)&&std::abs(got-wanted)<=tolerance);
}

static void loops(){
    Parameters p;p.set(Waveform,0.);p.set(Sync,1.);
    Config c(p.snapshot());
    assert(c.evolving&&c.beats()==4.);
    // The host reports its sample discontinuity one tick AFTER the
    // projected phase has wrapped. Each step still changes exactly once.
    for(double len:{1.,3.,4.,5.,8.,9.}){
        for(double phase:{0.,.25,.5,.75}){
            c.phase=phase;
            Motion m;
            int draws=0;
            for(int rep=0;rep<40;rep++)for(int q=0;q<int(len*100);q++){
                const double b=q*.01;
                const double y=m.step(c,.005,b,120,4,true,q==1,0,len);
                const int expected=rep*int(std::ceil(len/4.))+int(std::floor(b*.25+phase));
                closeValue(y,uniform(expected,c.seed));
                assert(m.serial==expected);
                if(m.serial!=draws)assert(m.serial==++draws);
            }
        }
    }
    for(int d=0;d<divCount;d++){
        c.division=d;c.phase=0;
        const double k=c.beats();
        // A seek may start late in the timeline. Exact multiples of a
        // triplet must never round up to one extra draw.
        Motion m;
        for(int i=0;i<2048;i++){
            const double b=(8+(i%6)+.003)*k;
            closeValue(m.step(c,.002,b,120,4,true,i%6==0,0,6*k),uniform(8+i,c.seed));
        }
    }
    // Preserve an existing 0.4 project verbatim on seek.
    c.evolving=false;c.division=15;
    Motion legacy;
    for(int r=0;r<30;r++)for(double b:{.0,.5,2.,3.999})
        closeValue(legacy.step(c,.005,b,120,4,true,b==0.,0,4.),uniform(0,c.seed));
    std::puts("PASS: projected and reported wraps, 24 divisions, shifted phase, odd loop lengths and legacy replay.");
}
static void control(){
    Parameters p;p.set(Waveform,0.);Config c(p.snapshot());
    Motion m;
    auto freeStep=[&](double dt,uint32_t trigger=0){return m.step(c,dt,0,120,4,false,false,trigger);};
    const double first=freeStep(0);
    c.hold=true;
    closeValue(freeStep(4.72),first);
    c.depth=.3;
    closeValue(freeStep(.01),.5+.3*(first-.5));
    c.depth=1;c.hold=false;
    closeValue(freeStep(.01),uniform(4,c.seed));
    closeValue(freeStep(.27),uniform(5,c.seed));
    closeValue(freeStep(.08,1),uniform(6,c.seed));
    closeValue(freeStep(.99,1),uniform(6,c.seed));
    closeValue(freeStep(.02,1),uniform(7,c.seed));
    c.sync=true;
    auto syncStep=[&](double b,uint32_t trigger=1){return m.step(c,.01,b,120,4,true,false,trigger,4.);};
    double v=syncStep(0.);
    closeValue(syncStep(2.,2),v);
    c.hold=true;closeValue(syncStep(3.99,2),v);
    closeValue(syncStep(.01,2),v);
    c.hold=false;closeValue(syncStep(.05,2),uniform(9,c.seed));
    closeValue(syncStep(3.98,2),uniform(9,c.seed));
    closeValue(syncStep(.1,2),uniform(10,c.seed));
    m.step(c,.01,0,120,4,false,false,2);
    closeValue(syncStep(0.,2),uniform(11,c.seed));
    std::puts("PASS: hold across changing Depth, transport continuity, free retrigger and sync restart.");
}
static void glide(){
    Parameters p;p.set(Waveform,0.);p.set(Rate,rateN(1.));p.set(Smooth,.12);
    Config c(p.snapshot());
    Motion m;
    auto next=[&](double dt){return m.step(c,dt,0,120,4,false,false,0);};
    double before=next(0.),after=uniform(1,c.seed);
    closeValue(next(.995),before);
    closeValue(next(.010),before+(after-before)*(-std::expm1(-.005/.024)));
    closeValue(next(.019),after+(before-after)*std::exp(-1.));
    // The filter under a hold must still match a live, never-held copy.
    Motion copy=m;double fixed=m.output;
    for(int j=0;j<2100;j++){
        c.hold=j<2099;
        const double heldOutput=next(.001);
        c.hold=false;
        const double running=copy.step(c,.001,0,120,4,false,false,0);
        closeValue(heldOutput,j<2099?fixed:running);
    }
    for(int val:{1,12,25,50,75,100}){
        p.set(Jitter,val/100.);Config cfg(p.snapshot()),legacy(p.snapshot(),false);
        assert(legacy.jitterHz()==10.);
        const double f=cfg.jitterHz();
        closeValue(f,val);
        double a=shape(cfg,.12,0.),b=shape(cfg,.12,1./f);
        closeValue(shape(cfg,.12,.25/f),.75*a+.25*b);
        closeValue(shape(cfg,.12,1./f),uniform(0,cfg.seed)+(2.*uniform(1,cfg.seed^0xcd3210u)-1.)*cfg.jitter*(2./3.));
    }
    std::puts("PASS: analytic Smooth edge, live filter behind Hold and six Jitter rates.");
}
static void partition(){
    Parameters p;p.set(Waveform,0.);
    for(double rate:{.0,1.,7.,40.,400.})for(double jitter:{.0,.01,.24,1.})for(double smooth:{.01,.12,.5,1.}){
        p.set(Rate,rateN(rate<=40.?rate:rate*.1));p.set(Boost,rate>40.);p.set(Jitter,jitter);p.set(Smooth,smooth);
        Config c(p.snapshot());
        Motion detailed,sparse;
        auto tick=[&](Motion& m,double dt){return m.step(c,dt,0,120,4,false,false,0);};
        closeValue(tick(sparse,0),tick(detailed,0));
        for(int i=0;i<260;i++){
            const int n=50+(i*157)%911;
            for(int sub=0;sub<n;++sub)tick(detailed,1.e-5);
            const double out=tick(sparse,n*1.e-5);
            closeValue(out,detailed.output,1.e-7);
            closeValue(sparse.filter.y,detailed.filter.y,1.e-7);
        }
    }
    std::puts("PASS: variable worker intervals vs a 100 kHz reference, 80 rate, jitter and smoothing combinations.");
}
// Across a partial cycle at a loop boundary the new level can arrive at
// the wrap itself. Check the exact amount of time spent at each level.
static void wrappedGlide(){
    Parameters p;p.set(Waveform,0.);p.set(Sync,1.);p.set(Smooth,.12);
    Config c(p.snapshot());
    for(int div:{10,17}){
        c.division=div;
        for(double phase:{.25,.5,.75,0.}){
            c.phase=phase;
            Motion m;
            const double old=m.step(c,0.,3.986,120.,4.,true,false,0,4.);
            const auto tick=m.serial;
            const double result=m.step(c,.011,.008,120.,4.,true,true,0,4.);
            const bool boundary=div==10||phase<=.5;
            assert(m.serial==tick+int(boundary));
            const double next=uniform(m.serial,c.seed);
            closeValue(result,next+(old-next)*std::exp(-.004/c.smooth));
        }
    }
    // A large render group can cross several real edges and the wrap.
    // Compare with a 100 kHz timeline in the same local window, starting
    // at non-zero loop locations and at one fractional loop per division.
    int cases=0;
    for(double start:{0.,.125,11.625})for(double length:{3.,3.375,5.75})
        for(int div=0;div<divCount;++div)for(double phase:{.0,.25,.5,.75}){
            c.phase=phase;c.division=div;
            constexpr double bpm=300.,speed=bpm/60.,dt=.032;
            const double first=start+length-.087;
            const double last=start+.073;
            Motion m;
            m.step(c,0,first,bpm,4.,true,false,0,length,0.,start);
            Motion dense=m;
            for(int i=1;i<=3200;++i){
                double beat=(i<1740?first:start-.087)+i*.00001*speed;
                dense.step(c,.00001,beat,bpm,4.,true,i==1740,0,length,0.,start);
            }
            m.step(c,dt,last,bpm,4.,true,true,0,length,0.,start);
            assert(m.serial==dense.serial);
            closeValue(m.output,dense.output,1.e-8);
            ++cases;
        }
    std::printf("PASS: wrap-triggered Smooth at shifted phases and long periods, %d subdivisions.\n",cases);
}
int main(){loops();control();glide();partition();wrappedGlide();}
