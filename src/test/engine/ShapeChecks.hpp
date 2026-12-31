#pragma once
#include "MeasuredLFO.hpp"

void shapeState(Factory make){
    using namespace sml;
    Host h{};Handle a(make(&h,20));auto* f=a.get();
    start(f);const auto base=dump(f);
    auto wide=multi(f);
    assert(name(f,0,18)=="Shape"&&name(f,0,19)=="Steps");
    assert(f->Dispatcher(fl::GetParamInfo,18,0)==4&&f->Dispatcher(fl::GetParamInfo,19,0)==1);
    assert(get(f,WaveShape)==32768&&get(f,Steps)==0);
    for(int i=0;i<=24;++i){
        const auto text=i==0?std::string("Off"):std::to_string(25-i);
        int value=set(f,Steps,int(std::lround(i*65536./24)));
        double out=-1.;
        assert(name(f,1,19,value)==text&&parse(Steps,text.c_str(),out)&&std::abs(out-i/24.)<1.e-10);
    }
    for(bool legacy:{false,true})for(int repeat:{0,1}){
        loadRecord(f,base);if(legacy)loadExtended(f,wide);
        set(f,Waveform,65536);set(f,Repeat,65536*repeat);
        const Record prior=dump(f);
        set(f,WaveShape,49152);set(f,Steps,65536);
        const Record current=dump(f);
        assert(current.size()==(legacy?560:172)&&current[4]==8);
        loadRecord(f,prior);
        assert(get(f,WaveShape)==32768&&!get(f,Steps));
        for(size_t k=0;k<current.size();++k){loadRecord(f,current,k);assert(dump(f)==prior);}
        for(int n:{156,160,164,168}){
            auto damaged=current;const uint32_t bad=65537;
            std::memcpy(damaged.data()+n,&bad,4);loadRecord(f,damaged);
            assert(dump(f)==prior);
        }
        auto bad=current;bad[4]=9;loadRecord(f,bad);assert(dump(f)==prior);
        loadRecord(f,current);assert(dump(f)==current&&get(f,WaveShape)==49152&&get(f,Steps)==65536);
        assert(f->info->controllers==(legacy?8:1));
        set(f,Steps,0);set(f,WaveShape,32768);assert(dump(f)==prior);
    }
    // The new origin must survive a v8 project. A pre-1.8 v6 project
    // retains the previous starting value and byte layout.
    for(auto wave:{Wave::Sine,Wave::Square}){
        loadRecord(f,base);set(f,Waveform,8192*int(wave));set(f,Rate,0);
        auto saved=dump(f);assert(saved[4]==8);loadRecord(f,saved);f->NewTick();
        assert(h.last==(wave==Wave::Sine?65536:0));
        saved.resize(156);saved[4]=6;loadRecord(f,saved);f->NewTick();
        assert(h.last==(wave==Wave::Sine?32768:65536)&&dump(f)==saved);
        set(f,WaveShape,43000);auto both=dump(f);assert(both[4]==8&&both[168]==1);
        loadRecord(f,both);assert(dump(f)==both);set(f,WaveShape,32768);
        f->NewTick();assert(h.last==(wave==Wave::Sine?32768:65536));
    }
    assert(!h.kills&&!h.dirty&&!h.edits);
    std::puts("PASS  v8 project round trip, malformed and truncated states, all Steps labels, legacy phases and output widths");
}
void measuredControls(Factory make){
    using namespace sml;
    Host h{};Handle a(make(&h,20));auto* f=a.get();start(f);set(f,Rate,0);
    auto assign=[&](Id id,double plainValue){set(f,id,int(std::lround(65536.*fromPlain(id,plainValue))));};
    auto sample=[&](int phase){assign(Phase,phase);f->NewTick();return h.last;};
    unsigned count=0;double worst=0.;
    for(auto& row:controlFixtures){
        assign(Waveform,int(row.wave));assign(WaveShape,row.shape);assign(Steps,row.steps);
        for(int j=0;j<9;++j){
            const int actual=sample(meterPhases[j]);
            const auto difference=std::abs(actual-row.value[j]*65536.);
            if(difference>.51)std::fprintf(stderr,"Measured mismatch wave=%u shape=%g count=%d phase=%d got=%d want=%.6f\n",
                unsigned(row.wave),row.shape,row.steps,meterPhases[j],actual,row.value[j]*65536.);
            assert(difference<=.51&&actual==int(std::lround(row.value[j]*65536.)));
            worst=std::max(worst,difference);++count;
        }
    }
    assign(WaveShape,0);
    for(auto& row:edgeReadings){
        assign(Waveform,int(row.wave));assign(Steps,row.steps);
        for(int j=0;j<19;++j){
            const int actual=sample(edgePhases[j]);
            const auto delta=std::abs(actual-row.value[j]*65536.);
            if(delta>.51)std::fprintf(stderr,"Edge mismatch wave=%u steps=%d phase=%d got=%d want=%.6f\n",
                unsigned(row.wave),row.steps,edgePhases[j],actual,row.value[j]*65536.);
            assert(delta<=.51&&actual==int(std::lround(row.value[j]*65536.)));
            worst=std::max(worst,delta);++count;
        }
    }
    assert(count==666);
    assign(Waveform,int(Wave::Sine));assign(WaveShape,0);
    for(int levels=1;levels<=24;++levels){
        assign(Steps,levels);
        assert(sample(25)==int(std::lround((levels/2)*65536./levels)));
        assert(sample(75)==int(std::lround(((levels+1)/2)*65536./levels)));
    }
    assign(Waveform,int(Wave::Up));
    for(int levels=1;levels<=24;++levels){
        assign(Steps,levels);std::set<int> unique;
        for(int i=0;i<100;++i)unique.insert(sample(i));
        assert(int(unique.size())==levels+1);
        for(int i=0;i<=levels;++i)assert(unique.count(int(std::lround(i*65536./levels)))==1);
    }
    assign(Waveform,int(Wave::Up));assign(WaveShape,50);assign(Steps,4);
    assign(Depth,75);assign(Offset,-18);
    assert(sample(0)==int(std::lround(.035*65536.)));
    assert(sample(50)==int(std::lround(.2225*65536.)));
    assign(Minimum,100);assign(Maximum,0);
    assert(sample(0)==int(std::lround(.965*65536.)));
    for(unsigned j=0;j<waveCount;++j){
        Parameters p;p.set(Waveform,j/8.);p.set(WaveShape,1.);p.set(Steps,1.);
        Config c(p.snapshot());
        assert((c.bend!=0.)==(j>=1&&j<=5));
        assert((c.steps!=0)==(j!=0&&j!=3&&j!=6));
    }
    std::printf("PASS  %u of %u measured LFO output codes, maximum pre-round error %.6f/65536, all 24 grids and half-step directions\n",
                count,count,worst);
}
void steppedRepeat(Factory make){
    using namespace sml;
    unsigned count=0;
    for(auto wave:{Wave::Glider,Wave::Stray})for(int n:{1,2,5,12,24})for(int sync:{0,1}){
        Host h{};Handle a(make(&h,20));auto* f=a.get();start(f);
        set(f,Waveform,int(wave)*8192);set(f,Steps,int(std::lround(65536*fromPlain(Steps,n))));
        set(f,Seed,33777);set(f,Phase,18740);set(f,Sync,sync*65536);
        set(f,Rate,57341);set(f,Division,3250);set(f,Jitter,43221);set(f,Smooth,59312);
        set(f,Repeat,65536);f->Dispatcher(fl::SetPlaying,0,1);
        const auto saved=dump(f);
        std::array<int,320> y{};
        auto readAt=[&](int k){h.beat=1440.+k/96.;h.millis=h.beat*500.;f->NewTick();return h.last;};
        for(int k=0;k<320;++k)y[k]=readAt(k);
        loadRecord(f,saved);
        for(int k=0;k<320;++k){
            const int index=(k*19+63)%320;
            f->Dispatcher(fl::Seek,0,0);assert(readAt(index)==y[index]);++count;
        }
    }
    std::printf("PASS  %u random seeks with Steps + Repeat + Jitter + Smooth in Hz and Sync\n",count);
}

// Independent reference for quantized, smoothed Glider. Locate every
// crossing by bisection, then filter each constant section in time order.
void steppedIntegral(){
    using namespace sml;
    double worst=0.,residual=0.;unsigned comparisons=0;
    for(int i=0;i<=200000;++i){
        const double u=i/200000.,x=RepeatCurve::crossing(u);
        residual=std::max(residual,std::abs(x*x*(3.-2.*x)-u));
        assert(x>=0.&&x<=1.);
    }
    assert(residual<1.e-15);
    for(double phase:{0.,.37,1.})for(double tau:{.002,.2,.99,8.,80.,106.})
    for(int count:{1,3,6,12,24}){
        constexpr unsigned seed=27976;
        RepeatCurve curve;
        auto at=[&](RepeatCurve& other,double x){
            return other.at(x,phase,tau,Wave::Glider,seed,RepeatCurve::Shape::Cubic,count);
        };
        double t=phase,y=0.;
        for(int i=0;i<60;++i){
            const double end=phase+i*.373;
            do{
                auto n=int64_t(std::floor(t));
                const auto a=uniform(n,seed),b=uniform(n+1,seed);
                const auto lo=t-n,hi=std::min(1.,end-n);
                auto level=[&](double x){return int(std::lround((a+(b-a)*x*x*(3.-2.*x))*count));};
                int v=level(lo),last=level(hi),dir=b>a?1:-1;
                if(i==0)y=v/double(count);
                double from=lo;
                while(v!=last){
                    double p=from,q=hi;
                    for(int j=0;j<54;++j){
                        const double mid=(p+q)*.5;
                        if(level(mid)==v)p=mid;else q=mid;
                    }
                    y+=(v/double(count)-y)*(-std::expm1(-(q-from)/tau));
                    v+=dir;from=q;
                }
                y+=(v/double(count)-y)*(-std::expm1(-(hi-from)/tau));
                t=std::min(end,n+1.);
            }while(t<end);
            auto actual=at(curve,end);
            worst=std::max(worst,std::abs(y-actual));
            assert(std::abs(actual-y)<2.e-11);++comparisons;
        }
        // Cross all the overlapping filter boundaries. A fresh calculation
        // and a seek inside this block must give bitwise identical outputs.
        for(int k=0;k<10;++k){
            double start=phase+82731.+k*std::ceil(7.5*tau+1.);
            for(double delta:{.0,.4,1.,.2,1.7,4.3}){
                RepeatCurve fresh;
                assert(at(curve,start+delta)==at(fresh,start+delta));++comparisons;
            }
        }
    }
    std::printf("PASS  %u stepped integration and seek checks, max bisection difference %.3g, cubic residual %.3g\n",comparisons,worst,residual);
}
