// Tests the compiled plugin through FL's public callbacks. All dates are
// absolute project coordinates. Changing earlier ticks must not move a draw.
void repeatState(Factory make){
    using namespace sml;
    Host h{};Handle fx(make(&h,20));auto* f=fx.get();
    assert(!get(f,Repeat)&&f->info->params==20);
    assert(run::parameterIndex(Seed)==9&&run::parameterIndex(Waveform)==14&&run::parameterIndex(Repeat)==17);
    assert(name(f,0,17)=="Repeat"&&name(f,1,17,0)=="Off"&&name(f,1,17,65536)=="On");
    assert(f->Dispatcher(fl::GetParamInfo,17,0)==1);
    start(f);auto old=dump(f);
    auto legacy=multi(f);
    for(int mode:{0,1,2,3}){
        loadRecord(f,old);
        if(mode&1)loadExtended(f,legacy);
        if(mode&2){
            set(f,Waveform,65536);set(f,Jitter,42360);set(f,Smooth,40000);
            auto oldGlider=dump(f);assert(oldGlider[4]==8);
            oldGlider.erase(oldGlider.begin()+156,oldGlider.begin()+172);oldGlider[4]=6;
            loadRecord(f,oldGlider);assert(dump(f)==oldGlider);
        }
        const auto original=dump(f);assert(!get(f,Repeat));
        set(f,Repeat,65536);const auto enabled=dump(f);
        assert(enabled.size()==((mode&1)?548:160)&&enabled[4]==7&&enabled[156]==1);
        loadRecord(f,original);assert(!get(f,Repeat)&&dump(f)==original);
        for(size_t limit=0;limit<enabled.size();limit++){
            loadRecord(f,enabled,limit);assert(!get(f,Repeat)&&dump(f)==original);
        }
        auto bad=enabled;bad[156]=2;loadRecord(f,bad);assert(dump(f)==original);
        bad=enabled;bad[4]=8;loadRecord(f,bad);assert(dump(f)==original);
        loadRecord(f,enabled);assert(get(f,Repeat)==65536&&dump(f)==enabled);
        assert(f->info->controllers==((mode&1)?8:1));
        set(f,Repeat,0);assert(dump(f)==original);
    }
    set(f,Repeat,65536);loadRecord(f,Record{1,0,0,0});assert(!get(f,Repeat));
    assert(!h.kills&&!h.edits);
    std::puts("PASS  Repeat state v7, 18 stable indices, off in v1-v6, legacy 8 outputs, malformed and short streams");
}


void repeatPosition(Factory make){
    using namespace sml;
    Host h{};Handle fx(make(&h,20));auto* f=fx.get();
    start(f);const auto baseline=dump(f);
    unsigned long long checked=0;int cases=0;
    for(Wave wave:{Wave::Random,Wave::Bin,Wave::Stray,Wave::Glider}){
        for(int mode=0;mode<32;mode++)for(int pair=0;pair<4;pair++){
            const bool sync=mode<divCount;
            loadRecord(f,baseline);
            auto assign=[&](Id p,double value){set(f,p,int(std::lround(65536.*value)));};
            assign(Waveform,fromPlain(Waveform,int(wave)));
            assign(Repeat,1.);assign(Sync,sync?1.:0.);
            assign(Seed,fromPlain(Seed,pair==0?0:pair==1?65535:pair==2?12345:32768));
            if(sync)assign(Division,fromPlain(Division,mode));
            else{
                constexpr double rates[]={0.,.01,.35,1.,3.557,18.,40.,40.};
                assign(Rate,rateN(rates[mode-divCount]));assign(Boost,mode>=30);
            }
            assign(Phase,pair==0?0.:pair==3?1.:.37);
            assign(Smooth,pair<2?0.:pair==2?.5:1.);assign(Jitter,pair%2==0?0.:pair==1?.43:1.);
            if(mode%3==0){assign(Minimum,.81);assign(Maximum,.05);assign(Depth,.79);assign(Offset,.47);}
            constexpr int ppqs[]={48,96,192,384,960};
            constexpr int rates[]={44100,48000,96000};
            constexpr float tempi[]={65.f,120.f,137.5f,192.f,300.f};
            const int ppq=ppqs[(mode+pair)%5],sr=rates[mode%3];
            const float tempo=tempi[(mode+3*pair)%5];
            fl::TimeSig ts{mode%2?16:12,4,ppq};
            f->Dispatcher(fl::SetTimeSig,0,Word(&ts));f->Dispatcher(fl::SetSampleRate,0,sr);
            f->Dispatcher(fl::SetSamplesPerTick,0,bits(60.f*sr/(ppq*tempo)));
            f->ProcessEvent(0,bits(tempo),0);
            f->Dispatcher(fl::SetPlaying,0,1);
            const auto preset=dump(f);
            const int64_t origin=(mode%4==0?0:mode%4==1?13*ppq+3:mode%4==2?923*ppq:3600000LL*ppq);
            auto at=[&](int tick){
                h.beat=double(origin+tick)/ppq;
                h.millis=h.beat*60000./tempo;
                f->NewTick();assert(h.last>=0&&h.last<=65536);
                return h.last;
            };
            constexpr int length=641;
            std::array<int,length> expected{};
            for(int i=0;i<length;++i)expected[i]=at(i);
            for(int i=0;i<length;++i){assert(at(i)==expected[i]);++checked;}
            // Stopped preview ticks, different seed, different form, then direct restore.
            f->Dispatcher(fl::SetPlaying,0,0);int queries=h.queries;
            for(int i=0;i<37;++i)f->NewTick();
            assert(h.queries==queries);
            set(f,Seed,999);set(f,Waveform,8192);f->NewTick();
            loadRecord(f,preset);f->Dispatcher(fl::SetPlaying,0,1);
            for(int i=0;i<length;++i){
                int index=(i*137+171)%length;
                if(i%3==0)f->Dispatcher(fl::Seek,0,0);
                if(i%83==0){set(f,Bypass,65536);f->NewTick();set(f,Bypass,0);}
                if(i%79==0){f->Dispatcher(fl::SetEnabled,0,0);f->NewTick();f->Dispatcher(fl::SetEnabled,0,1);}
                if(i%73==0){set(f,Repeat,0);at((i+123)%length);set(f,Repeat,65536);}
                if(i%67==0){set(f,Hold,65536);const int held=h.last;at((i+318)%length);assert(h.last==held);set(f,Hold,0);}
                int actual=at(index);
                if(actual!=expected[index])std::fprintf(stderr,"Mismatch wave %d mode %d case %d index %d got %d expected %d\n",int(wave),mode,pair,index,actual,expected[index]);
                assert(actual==expected[index]);++checked;
            }
            // A fresh instance starts in the middle with no preceding ticks.
            Host fresh{};Handle other(make(&fresh,40));loadRecord(other.get(),preset);
            auto* g=other.get();g->Dispatcher(fl::SetTimeSig,0,Word(&ts));g->Dispatcher(fl::SetSampleRate,0,sr);
            g->Dispatcher(fl::SetSamplesPerTick,0,bits(60.f*sr/(ppq*tempo)));
            g->ProcessEvent(0,bits(tempo),0);g->Dispatcher(fl::SetPlaying,0,1);
            for(int i:{311,0,637,1,47,278}){
                fresh.beat=double(origin+i)/ppq;fresh.millis=fresh.beat*60000./tempo;
                g->NewTick();assert(fresh.last==expected[i]);++checked;
            }
            ++cases;
        }
    }
    assert(h.localQueries>0&&h.msQueries>0&&!h.kills);
    std::printf("PASS  Repeat: %d setups, %llu matched ticks. All four waves, 24 Sync divisions and Hz 0-400, seek, loop, stop, restore, cold start, Hold, bypass\n",cases,checked);
}


void repeatControls(Factory make){
    using namespace sml;
    Host h{};Handle a(make(&h,20));auto* f=a.get();start(f);
    auto assign=[&](Id id,double plainValue){set(f,id,int(std::lround(fromPlain(id,plainValue)*65536.)));};
    assign(Seed,12345);assign(Division,9);set(f,Sync,65536);
    f->Dispatcher(fl::SetPlaying,0,1);
    auto pos=[&](double beat,double ms){
        h.beat=beat;h.millis=ms;f->NewTick();return h.last;
    };
    assert(!get(f,Repeat));int first=pos(0,0);
    for(int t=1;t<384;t++)pos(double(t)/96.,t*500./96.);
    assert(pos(0,0)!=first);
    set(f,Repeat,65536);
    assert(pos(0,0)==first);
    for(int n=0;n<42;n++){
        auto value=int(std::lround(uniform(n,12345)*65536.));
        assert(pos(n,500*n)==value);assert(pos(n+.5,500*n+250)==value);
    }
    int same=pos(4,2000);assign(Seed,12346);assert(pos(4,2000)!=same);assign(Seed,12345);assert(pos(4,2000)==same);
    f->Dispatcher(fl::Seek,0,0);int before=h.count;assert(pos(4,2000)==same&&h.count==before+1);
    // Time signatures can change on a song timeline. Hz uses its local ms,
    // never elapsed wall time or an integral restarted at the current beat.
    set(f,Sync,0);set(f,Rate,65536);
    assert(pos(17,2500)==int(std::lround(uniform(100,12345)*65536.)));
    assert(pos(17,5000)==int(std::lround(uniform(200,12345)*65536.)));
    set(f,Jitter,65536);set(f,Smooth,65536);
    const int fromTime=pos(17,6234.25);
    f->ProcessEvent(0,bits(75.f),0);pos(6,1800);
    assert(fromTime==pos(17,6234.25));
    pos(NAN,INFINITY);pos(-INFINITY,-INFINITY);pos(1.e99,1.e99);
    assert(h.last>=0&&h.last<=65536);
    // Switching to an unseeded waveform must remove all repeat-clock work.
    int oldQueries=h.localQueries+h.msQueries;
    for(Wave w:{Wave::Sine,Wave::Triangle,Wave::Square,Wave::Up,Wave::Down}){
        assign(Waveform,int(w));for(int i=0;i<400;++i)pos(i/96.,i*500./96.);
    }
    assert(get(f,Repeat)==65536&&oldQueries==h.localQueries+h.msQueries);
    std::puts("PASS  original free-running default, exact indexed draws, seed changes, time-based Hz, local jumps, non-seeded isolation");
}

// Independently integrate the continuous curve at high resolution. In
// particular this catches an incorrect cubic term even if seek == playback.
void repeatMath(){
    using namespace sml;
    using Form=RepeatCurve::Shape;
    double worst=0.;
    for(auto form:{Form::Step,Form::Cubic,Form::Line}){
        for(double tau:{.004,.25,.5,1.,3.,8.,80.,106.}){
            for(double phase:{0.,.43,1.}){
                RepeatCurve curve;
                Wave w=form==Form::Cubic?Wave::Glider:Wave::Random;
                constexpr uint32_t seed=65535;
                auto reference=[&](double x){
                    auto i=int64_t(std::floor(x));double a=uniform(i,seed),b=uniform(i+1,seed),f=x-i;
                    if(form==Form::Step)return a;
                    return a+(b-a)*(form==Form::Line?f:f*f*(3.-2.*f));
                };
                double y=reference(phase),x=phase;
                for(double end:{phase,phase+.007,phase+.6,phase+2.04,phase+3.129}){
                    while(x<end){
                        double next=std::min({x+1./24000.,std::floor(x)+1.,end});
                        y+=(reference((x+next)*.5)-y)*(-std::expm1(-(next-x)/tau));
                        x=next;
                    }
                    double direct=curve.at(end,phase,tau,w,seed,form);
                    worst=std::max(worst,std::abs(direct-y));assert(worst<1.e-6);
                }
                double cached=0.;
                for(int i=0;i<4200;++i)cached=curve.at(i+phase+.1,phase,tau,w,seed,form);
                RepeatCurve other;
                assert(cached==other.at(4199+phase+.1,phase,tau,w,seed,form));
            }
        }
    }
    std::printf("PASS  analytic smoothing versus independent integration, worst normalized error %.9g\n",worst);
}

