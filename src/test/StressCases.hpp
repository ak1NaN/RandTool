#pragma once
// Identical stress cases for the macOS and Win32 test hosts.
#include <thread>

namespace {

static void history(){
    using sml::Scope;
    Scope s;unsigned long long t=0;
    assert(sizeof s<=4128);
    // Probe every wrap of the 15-bit millisecond counter in a 12 hour run.
    for(unsigned long long wrap=1;wrap<=1319;wrap++){
        s.clear();
        const auto center=wrap*(Scope::mask+1ull);
        for(int i=-1000;i<1000;i++){
            t=center+i;
            s.write((t+.1)*.001,(i+1000)&4095,1);
        }
        int k=0;unsigned prior=0;
        s.backwards(t,[&](unsigned age,int level){
            assert(age==unsigned(k)&&level==1999-k&&age>=prior);
            prior=age;++k;return true;
        });
        assert(k==1024);
        for(bool smooth:{false,true}){
            double right=1.;unsigned vertices=0;
            auto x=s.trace(t,.8,smooth,[&](double position,int v){
                assert(position>=0&&position<=right&&v>=0&&v<=int(Scope::maximum));
                right=position;vertices++;
            });
            assert(x==1999&&vertices<=2*Scope::capacity+3&&right==0.);
        }
    }
    std::puts("PASS  12-bit scope, 1319 clock wraps, bounded memory and vertex count");
}
static void many(Factory make){
    using namespace sml;
    constexpr int count=128;
    std::array<Host,count> hosts{};
    std::vector<Handle> fx;
    fl::TimeSig ts{16,4,960};
    for(int i=0;i<count;i++){
        fx.emplace_back(make(&hosts[i],500+i));auto* f=fx.back().get();
        assert(f&&f->info->controllers==1);start(f);
        f->Dispatcher(fl::SetTimeSig,0,Word(&ts));
        f->Dispatcher(fl::SetPlaying,0,1);f->Dispatcher(fl::SetSampleRate,0,96000);
        f->Dispatcher(fl::SetSamplesPerTick,0,bits(20.f));f->ProcessEvent(0,bits(300.f),0);
        set(f,Waveform,(i%9)*8192);set(f,Rate,65536);set(f,Boost,65536);
        set(f,Sync,(i/9)%2?65536:0);set(f,Division,0);
        set(f,Jitter,65536);set(f,Smooth,16384);
        set(f,Skew,45678);set(f,PulseWidth,28672);
    }
    constexpr int ticks=24000;
    using clock=std::chrono::steady_clock;
    auto t=clock::now();
    for(int step=0;step<ticks;step++){
        auto local=step%3840;
        for(int i=0;i<count;++i){
            hosts[i].beat=double(local)/960.;
            auto* f=fx[i].get();
            if(local==0)f->Dispatcher(fl::Seek,0,0);
            f->NewTick();
        }
    }
    double micros=std::chrono::duration<double,std::micro>(clock::now()-t).count();
    int sent=0;
    for(int i=0;i<count;i++){
        auto& h=hosts[i];assert(h.count&&h.routes==1&&h.lastTag==500+i&&h.last>=0&&h.last<=65536);
        assert(!h.kills&&!h.dirty&&!h.edits);sent+=h.count;
    }
    std::printf("PASS  %d instances, %d ticks each, 960 PPQ / 300 BPM and 400 Hz, %d events, %.2f us per batch (simulated)\n",count,ticks,sent,micros/ticks);
}
// Deliberately align every instance on a short, fast loop. Keep the second
// pass after a very distant seek to catch accidental elapsed-time state.
static void manyRepeat(Factory make){
    using namespace sml;
    constexpr int count=128,length=3840;
    std::array<Host,count> hosts{};
    std::vector<Handle> fx;
    fl::TimeSig ts{16,4,960};
    constexpr Wave choices[]={Wave::Random,Wave::Stray,Wave::Bin,Wave::Glider};
    for(int i=0;i<count;++i){
        fx.emplace_back(make(&hosts[i],500+i));auto* f=fx.back().get();
        start(f);f->Dispatcher(fl::SetTimeSig,0,Word(&ts));
        f->Dispatcher(fl::SetPlaying,0,1);f->Dispatcher(fl::SetSampleRate,0,96000);
        f->Dispatcher(fl::SetSamplesPerTick,0,bits(20.f));f->ProcessEvent(0,bits(300.f),0);
        set(f,Waveform,int(choices[i%4])*8192);set(f,Rate,65536);set(f,Boost,65536);
        set(f,Sync,(i/4)%2?65536:0);set(f,Division,0);
        set(f,Jitter,65536);set(f,Smooth,65536);set(f,Repeat,65536);
    }
    std::vector<int> check(count*length);
    using clock=std::chrono::steady_clock;
    double total=0.,cold=0.;
    for(int pass=0;pass<3;++pass){
        auto t=clock::now();
        for(int step=0;step<length;++step){
            for(int i=0;i<count;++i){
                auto& host=hosts[i];
                host.beat=double(step)/960.+(pass==1?6733248.:0.);
                host.millis=host.beat*200.;
                auto* f=fx[i].get();
                if(!step)f->Dispatcher(fl::Seek,0,0);
                f->NewTick();
                assert(host.last>=0&&host.last<=65536&&host.routes==1);
                if(!pass)check[step*count+i]=host.last;
                if(pass==2)assert(host.last==check[step*count+i]);
            }
            if(pass==1&&!step)cold=std::chrono::duration<double,std::micro>(clock::now()-t).count();
        }
        total+=std::chrono::duration<double,std::micro>(clock::now()-t).count();
    }
    std::printf("PASS  Repeat: 128 simultaneous instances, maximum Jitter/Smooth, 400 Hz or 1/64, %.2f us/batch, %.2f us for 128 cold seeks (simulated)\n",total/(3*length),cold);
}
static void competing(Factory make){
    using namespace sml;
    Host h{};Handle a(make(&h,30));auto* f=a.get();
    start(f);
    const Record classic=dump(f);set(f,Waveform,8192);
    const Record newer=dump(f);assert(classic.size()==76&&newer.size()==172);
    std::atomic<bool> ready{false},finish{false};
    std::thread mix([&]{
        ready.store(true);
        do{for(int i=0;i<1024;i++)f->NewTick();}while(!finish.load());
    });
    while(!ready.load())std::this_thread::yield();
    for(int i=0;i<20000;i++){
        if(i%449==0)loadRecord(f,i%2?classic:newer);
        set(f,Waveform,(i%9)*8192);set(f,Phase,(i*487)&65535);
        set(f,Smooth,(i*4091)&65535);set(f,Jitter,65536-((i*2017)&65535));
        set(f,Rate,(i*2127)&65535);
        if(i%41==0)set(f,Repeat,(i&1)?65536:0);
        if(i%29==0){
            auto s=dump(f);
            assert(s.size()==76||s.size()==156||s.size()==160||s.size()==172);
        }
    }
    finish.store(true);mix.join();
    assert(h.count&&h.routes==1&&!h.kills&&!h.dirty);
    std::puts("PASS  20,000 concurrent wave switches, state recall and automation during ticks");
}
}
