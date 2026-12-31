// The benchmark uses the built dylib with an in-memory receiver.
void bench(Factory make){
    using Clock=std::chrono::steady_clock;
    using namespace sml;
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
        set(f,sml::Waveform,0);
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
}
