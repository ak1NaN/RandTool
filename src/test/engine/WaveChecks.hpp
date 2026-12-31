// Exercise the factory and exported FL ABI, not another copy of the engine.
using Record=std::vector<unsigned char>;
Record dump(Fx* f){
    IStream* s=memory();f->SaveRestoreState(s,TRUE);rewindState(s);
    Record bytes(1024);ULONG n=0;
    s->Read(bytes.data(),ULONG(bytes.size()),&n);s->Release();
    assert(n&&n<bytes.size());bytes.resize(n);return bytes;
}
void loadRecord(Fx* f,const Record& r,size_t limit=1024){
    auto* s=memory();ULONG n=0;
    const auto length=std::min(limit,r.size());
    assert(s->Write(r.data(),ULONG(length),&n)==S_OK&&n==length);
    rewindState(s);f->SaveRestoreState(s,FALSE);s->Release();
}
void waveFiles(Factory make){
    using namespace sml;
    Host h{};Handle a(make(&h,20));Fx* f=a.get();
    start(f);const auto old=read(f);
    auto wide=multi(f);
    for(bool legacy:{false,true}){
        if(legacy)loadExtended(f,wide);else apply(f,old);
        set(f,PulseWidth,56923);set(f,Skew,10240);
        int j[waveCount],s[waveCount];
        for(unsigned k=0;k<waveCount;k++){
            set(f,Waveform,k*8192);
            j[k]=set(f,Jitter,3511*k+7);s[k]=set(f,Smooth,64000-7200*k);
            assert(name(f,1,14,int(k*8192))==waves[k]);
        }
        auto state=dump(f);
        // The current Glider needs an explicit new-curve flag. Simulate
        // the bytes written by 1.7 before probing its v6 decoder.
        assert(state[4]==8&&state.size()==(legacy?560:172));
        state.erase(state.begin()+156,state.begin()+172);state[4]=6;
        assert(state.size()==(legacy?544:156));
        apply(f,old);assert(!get(f,Waveform)&&get(f,PulseWidth)==32768&&get(f,Skew)==32768);
        const auto baseline=dump(f);
        for(size_t i=0;i<state.size();i++){
            loadRecord(f,state,i);assert(dump(f)==baseline);
        }
        for(int off:{4,8,12,68,72,76,80,84,88,92,152}){
            auto damaged=state;uint32_t bad=0x70eeeeee;
            std::memcpy(damaged.data()+off,&bad,4);
            loadRecord(f,damaged);assert(dump(f)==baseline);
        }
        loadRecord(f,state);assert(dump(f)==state);
        assert(f->info->controllers==(legacy?8:1));
        assert(get(f,Waveform)==65536&&get(f,PulseWidth)>56000);
        for(unsigned k=0;k<waveCount;k++){
            set(f,Waveform,8192*k);
            assert(get(f,Jitter)==j[k]&&get(f,Smooth)==s[k]);
            h.routes=0;f->NewTick();assert(h.routes==(legacy?255u:1u));
        }
        apply(f,old);
        for(unsigned k=1;k<waveCount;k++){
            set(f,Waveform,k*8192);assert(!get(f,Jitter)&&!get(f,Smooth));
        }
        set(f,Waveform,0);
        assert(dump(f)==baseline);
    }
    assert(!h.kills&&!h.dirty);
    std::puts("PASS  v6 state, every truncated length, malformed fields, 1/8 outputs, v4 fallback, per-wave Jitter and Smooth");
}
void formTest(Factory make){
    using namespace sml;
    Host h{};Handle a(make(&h,20));auto* f=a.get();
    start(f);
    set(f,Sync,65536);set(f,Division,int(std::lround(65536.*9./23.)));
    f->Dispatcher(fl::SetPlaying,0,1);
    f->Dispatcher(fl::SetSampleRate,0,48000);
    auto run=[&](double t){h.beat=t;f->NewTick();return h.last;};
    for(int ppq:{48,96,192,384,960}){
        fl::TimeSig ts{16,4,ppq};f->Dispatcher(fl::SetTimeSig,0,Word(&ts));
        for(float bpm:{65.f,92.5f,120.f,137.5f,179.f,300.f}){
            f->ProcessEvent(0,bits(bpm),0);
            f->Dispatcher(fl::SetSamplesPerTick,0,bits(48000.f*60.f/(bpm*ppq)));
            set(f,Waveform,0);set(f,Jitter,60000);set(f,Smooth,65000);run(70.);
            set(f,Waveform,8192);assert(get(f,Smooth)==0&&get(f,Jitter)==0);
            for(int phase=0;phase<4;phase++){
                set(f,Phase,phase*16384);
                for(int t=0;t<=ppq;t++){
                    double beat=t/double(ppq);
                    int expected=int(std::lround(32768.*(1.+std::cos(2.*sml::pi*(beat+.25*phase)))));
                    assert(std::abs(run(1000.+beat)-expected)<=1);
                }
            }
            set(f,Phase,0);const int q=16384;
            set(f,Waveform,16384);assert(run(2.)==0&&run(2.25)==2*q&&run(2.5)==4*q&&run(2.75)==2*q);
            set(f,Skew,65536);assert(run(2.5)==int(std::lround(65536.*.5/.96)));set(f,Skew,32768);
            // In Sync, a hard edge is issued at its nearest FL tick.
            set(f,Waveform,24576);
            assert(run(0.)==0&&run(.5-1./ppq)==0&&run(.5)==65536&&run(.75)==65536&&run(1.)==0);
            set(f,PulseWidth,0);assert(run(1.125)==0);
            set(f,PulseWidth,65536);assert(run(1.875)==65536);set(f,PulseWidth,32768);
            set(f,Waveform,32768);assert(run(2.)==0&&run(2.25)==q&&run(2.75)==3*q);
            set(f,Waveform,40960);assert(run(2.)==4*q&&run(2.25)==3*q&&run(2.75)==q);
            set(f,Waveform,49152);bool high=false,low=false;
            for(int i=0;i<64;i++){
                int x=run(i);assert(x==0||x==65536);low|=x==0;high|=x==65536;assert(run(i+.5)==x);
            }
            assert(high&&low);
            set(f,Waveform,57344);
            for(int i=0;i<32;i++){
                assert(run(i)==32768);
                int a=run(i+.25);assert(run(i+.5)==32768);
                int b=run(i+.75);assert(a!=32768||b!=32768);
            }
            set(f,Waveform,65536);
            for(int i=0;i<16;i++){
                int first=run(i),middle=run(i+.5),last=run(i+1);
                assert(first==int(std::lround(uniform(i,67)*65536.)));
                assert(std::abs(2*middle-first-last)<=1);
            }
        }
    }
    set(f,Waveform,8192);set(f,Phase,0);assert(run(0)==65536&&run(.5)==0);
    set(f,Hold,65536);assert(run(4.)==0);
    set(f,Waveform,32768);set(f,Phase,16384);assert(run(5.)==0);
    set(f,Hold,0);assert(run(5.)==16384);
    set(f,Waveform,8192);set(f,Phase,0);set(f,Minimum,65536);set(f,Maximum,0);
    assert(run(6.)==0&&run(6.5)==65536);
    assert(!h.kills&&!h.dirty);
    std::puts("PASS  nine waveforms, exact sine quadrants, clean transitions, skew, pulse, Hold, inversion, 30 timing configurations");
}
