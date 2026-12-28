// Offline timings. No window or device. The mixing benchmark calls the
// actual DLL through a no-op host. UI drawing times include GDI+, excluding
// window compositing, FL scheduling and any receiving effect.
void bench(Factory make){
    using Clock=std::chrono::steady_clock;
    using namespace sml;
    using namespace sml::win;
    Host h{};
    constexpr int ppq=96;
    auto stopwatch=[](auto run,int it){
        auto t=Clock::now();
        for(int i=0;i<it;i++)run(i);
        return std::chrono::duration<double,std::micro>(Clock::now()-t).count()/it;
    };
    {
        Handle a(make(&h,32));
        auto* f=a.get();
        auto state=read(f);
        state.run=1;state.values[1]=65536;state.values[2]=0;
        f->Dispatcher(fl::SetSampleRate,0,44100);
        f->Dispatcher(fl::SetSamplesPerTick,0,bits(44100.f/(2*ppq)));
        f->ProcessEvent(0,bits(120.f),0);
        f->Dispatcher(fl::SetPlaying,0,1);
        for(int count:{1,8}){
            state.outputs=count;
            apply(f,state);
            for(int j:{0,1}){
                set(f,sml::Jitter,j*65536);set(f,sml::Smooth,j*32768);
                h.routes=0;h.count=0;
                auto op=[&](int k){h.beat=double(k)/ppq;f->NewTick();};
                stopwatch(op,800);
                std::array<double,5> times{};
                for(auto& t:times)t=stopwatch(op,120000);
                std::sort(times.begin(),times.end());double t=times[2];
                assert(h.routes==((1u<<count)-1)&&h.count>0);
                std::printf("BENCH controller %d output(s), Smooth %d%% Jitter %d%%, %.4f us/tick, %.5f%% of one core (192 ticks/s)\n",
                             count,j*50,j*100,t,t*192/10000.);
            }
        }
    }
    Editor p(&h,24);Panel ui(&p);
    auto* bm=ui.surface.get();assert(bm&&ui.session.token);
    p.setRun(true);p.edit(Rate,rateN(32.));p.edit(Smooth,.12);p.edit(Jitter,.55);
    for(int j=0;j<1800;++j)p.NewTick();
    auto values=p.knobs.snapshot();Config c(values);
    auto op=[&](int i){Canvas paint(bm,ui.fonts.get());paint.waveform(p,c,p.displayValue.load());
        paint.value((i*307)%65537);};
    auto all=[&](int){Canvas paint(bm,ui.fonts.get());paint.full(p,values,c,L"Running",false,false);};
    stopwatch(all,4);stopwatch(op,10);
    auto v=stopwatch(op,480),r=stopwatch(all,40);
    printf("BENCH 480x350 GDI+ scope with readout every frame %.1f us/frame, %.3f%% of one core at 30 fps. Full redraw %.1f us.\n",
        v,v*30/10000.,r);
}
