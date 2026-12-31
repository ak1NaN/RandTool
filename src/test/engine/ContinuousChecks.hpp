#include "ContinuousFixtures.hpp"
// Verify conditional shapes independently of any device's random seed.
void continuousDraws(Factory make){
    using namespace sml;
    double worstG=0.,worstS=0.;
    for(auto& row:glideObserved){
        for(int j=0;j<20;++j){
            const double prediction=row[0]+2.*(row[10]-row[0])*curves::glide(j*.05);
            worstG=std::max(worstG,std::abs(prediction-row[j]));
        }
    }
    for(int k=0;k<4;++k){
        for(int j=0;j<=50;++j){
            const int half=j<25?0:1;
            const curves::Stray part{inferredSlopes[k][half],inferredSlopes[k][half+1]};
            worstS=std::max(worstS,std::abs(part.value(j*.04-half)-strayObserved[k][j]));
        }
    }
    assert(worstG<3.e-7&&worstS<3.e-4);
    for(int j=0;j<=10000;++j){
        const double x=j*.0001;
        assert(std::abs(curves::glide(curves::inverse(x))-x)<1.e-14);
    }
    // Exercise the actual library at a frozen rate. Legacy projects must
    // retain their old stepped Stray and cubic Glider after a round trip.
    Host h{};Handle a(make(&h,20));auto* f=a.get();start(f);set(f,Rate,0);
    auto assign=[&](Id id,double v){set(f,id,int(std::lround(fromPlain(id,v)*65536.)));};
    auto base=dump(f);
    for(auto wave:{Wave::Stray,Wave::Glider}){
        loadRecord(f,base);assign(Waveform,int(wave));assign(Seed,13);
        const auto saved=dump(f);
        assert(saved.size()==172&&saved[4]==8&&!saved[168]);
        for(bool old:{false,true}){
            auto record=saved;
            if(old){record.resize(156);record[4]=6;}
            loadRecord(f,record);assert(record==dump(f));
            for(int i=0;i<100;++i){
                assign(Phase,i);f->NewTick();
                const double x=i*.01;
                const double origin=uniform(0,13),next=uniform(1,13);
                const double w=old?x*x*(3.-2.*x):curves::glide(x);
                const int half=i<50?0:1;
                const double value=wave==Wave::Glider?origin+(next-origin)*w:
                    old?point(wave,0,13):curves::Stray::segment(half,13).value(2.*x-half);
                const auto want=int(std::lround(value*65536.));
                if(h.last!=want)std::fprintf(stderr,"Frozen draw %u old %d phase %d got %d expected %d\n",unsigned(wave),old,i,h.last,want);
                assert(h.last==want);
            }
        }
    }
    std::printf("PASS  284 phase readings, max conditional error Glider %.3g, Stray %.3g, 400 legacy and current controller values\n",worstG,worstS);
}

void continuousResponse(){
    using namespace sml;
    using S=RepeatCurve::Shape;
    double peak=0.;int count=0;
    // Independently integrate a high-resolution point stream through a
    // one-pole filter. No root finder, cached history, or precomputed weights.
    for(auto kind:{S::Stray,S::Glide})for(double tau:{.1,.25,1.7,16.,160.})
    for(int steps:{0,1,2,5,24}){
        const auto form=kind==S::Stray?Wave::Stray:Wave::Glider;
        constexpr int seed=12345;
        RepeatCurve c;
        c.at(0.,0.,tau,form,seed,kind,steps);
        for(auto n:{0,1,4,23,133}){
            const auto segment=curves::Stray::segment(n,seed);
            const auto a=uniform(n,seed),b=uniform(n+1,seed);
            for(double lo:{0.,.168}){
                const double hi=lo==0.?1.:.762;
                const double length=hi-lo;
                constexpr int samples=65536;
                const double dt=length/samples,gain=-std::expm1(-dt/tau);
                double value=.173;
                for(int j=0;j<samples;++j){
                    const double x=lo+(j+.5)*dt;
                    const double v=kind==S::Stray?segment.value(x):a+(b-a)*curves::glide(x);
                    const double y=steps?std::floor(v*steps+.5)/steps:v;
                    value+=(y-value)*gain;
                }
                const double actual=steps||kind==S::Stray?c.staircase(n,lo,hi).apply(.173):
                                                            c.section(n,.173,lo,length);
                const double error=std::abs(actual-value);
                if(!(error<8.e-5))std::fprintf(stderr,"Smoothing %u n %d steps %d tau %g start %g got %.9f expected %.9f\n",unsigned(kind),n,steps,tau,lo,actual,value);
                assert(error<8.e-5);peak=std::max(error,peak);++count;
            }
        }
        for(double x:{500031.21,500031.72,500030.02,500057.56,877.12,0.3,500031.72}){
            RepeatCurve fresh;
            assert(fresh.at(x,0.,tau,form,seed,kind,steps)==c.at(x,0.,tau,form,seed,kind,steps));
        }
    }
    std::printf("PASS  %d continuous filter checks against 65536 midpoints each, max difference %.3g, 350 independent seeks\n",count,peak);
}
