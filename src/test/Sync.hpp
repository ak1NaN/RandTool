// The grid checks use simulated host positions rounded to integer samples.
// A one-block VST callback is never assumed to be a Fruity NewTick.
void precision(Factory make){
    using namespace sml;
    using namespace run;
    for(double bpm:{72.,120.,137.5,140.,179.,300.})for(int ppq:{48,96,192,384,960}){
        for(double sr:{44100.,48000.,96000.}){
            double spt=sr*60./(bpm*ppq);
            for(int div=0;div<divCount;++div){
                const double period=divisions[div].quarters;
                for(double phase:{0.,.01,.17,.25,.33,.5,.78,.99,1.}){
                    for(int k:{1,3,10,103,2001,76543}){
                        double ideal=(k-phase)*period*ppq;
                        int64_t target=int64_t(std::ceil(ideal-.5-1.e-7));
                        for(int j=-1;j<=1;++j){
                            const double tick=double(target+j);
                            const double host=std::floor(tick*spt)/(spt*ppq);
                            double aligned=SyncClock::position(host,ppq,spt,true);
                            auto index=std::floor(aligned/period+phase);
                            assert(index==k+(j<0?-1:0));
                            auto exact=SyncClock::position(host,ppq,spt,false);
                            assert(std::abs(exact*ppq-tick)<.00001);
                        }
                    }
                }
            }
        }
    }
    // Compare a four-beat loop to a continuous timeline. At shifted
    // phases wrapping is not itself a new random step.
    for(int divisionsIndex:{0,1,2,3,4,5,6,7,9,11,13,15}){
        for(double phase:{0.,.01,.17,.25,.5,.75,.99,1.})for(double smooth:{0.,.023}){
            Parameters initial;Config settings(initial.snapshot());
            settings.sync=true;settings.division=divisionsIndex;settings.phase=phase;settings.smooth=smooth;
            Motion repeated,continuous;
            const double spt=44100./192.;
            for(int i=0;i<384*12;++i){
                const double raw=std::round((i%384)*spt)/spt/96.;
                double t=SyncClock::position(raw,96,spt,!smooth);
                double u=SyncClock::position(double(i)/96.,96,spt,!smooth);
                double wrap=repeated.wasLocked?SyncClock::wrapLength(repeated.priorBeat,t,96):0.;
                auto a=repeated.step(settings,1./192,t,120,4,true,i%384==0,0,wrap,0.,t);
                auto b=continuous.step(settings,1./192,u,120,4,true,false,0);
                assert(repeated.serial==continuous.serial&&std::abs(a-b)<1.e-8);
            }
        }
    }
    std::puts("PASS  shifted loops vs continuous playback, Smooth on/off, triplets, no extra draws");
    assert(SyncClock::position(NAN,96,220,true)==0.);
    assert(SyncClock::position(2.,0.,220,true)==2.);
    std::puts("PASS  24 divisions, 9 phase settings, 5 PPQs, 6 tempos, 3 sample rates and long playhead positions");
    for(double bpm:{120.,140.,300.}){
        Host h{};Handle a(make(&h,51));auto* f=a.get();
        const int ppq=96,sr=44100;
        const double spt=sr*60./(ppq*bpm);
        fl::TimeSig s{16,4,ppq};
        f->Dispatcher(fl::SetTimeSig,0,Word(&s));
        f->Dispatcher(fl::SetSampleRate,0,sr);
        f->Dispatcher(fl::SetSamplesPerTick,0,bits(float(spt)));
        f->ProcessEvent(0,bits(float(bpm)),0);f->Dispatcher(fl::SetPlaying,0,1);
        auto setup=read(f);
        setup.run=1;setup.values[1]=65536;setup.values[2]=0;
        setup.values[9]=13;
        apply(f,setup);
        int prev=0;double latest=0;int late=0;
        for(int tick=0;tick<ppq*1024;tick++){
            const int within=tick%(ppq*4);
            const double sample=std::floor(within*spt);
            h.beat=sample/(ppq*spt);
            f->NewTick();
            int expected=int(std::lround(uniform(tick/6,13)*65536.));
            assert(expected==h.last);
            if(tick%6==0&&expected!=prev){
                double error=std::abs(sample-within*spt)*1000./sr;
                latest=std::max(latest,error);
                if(std::floor(h.beat*16.)<within/6)++late;
            }
            prev=expected;
        }
        assert(latest<=1000./sr);
        printf("SIMULATED 44.1 kHz 96 PPQ %.1f BPM 1/64: 16384 steps verified on plugin, %d raw floor under-runs, worst grid error %.6f ms\n",bpm,late,latest);
    }
}
