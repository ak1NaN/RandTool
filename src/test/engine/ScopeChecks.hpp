#pragma once
// Test the graph, separately from the controller. A crossing is counted
// just once even when the path visits the same point twice.
void fixedWindowChecks(){
    using namespace sml;
    constexpr int ticks=192;
    constexpr double tau=6.283185307179586;
    Parameters p;Config c(p.snapshot());c.wave=Wave::Sine;
    c.jitter=c.smooth=0.;c.depth=c.hi=1.;c.offset=c.lo=0.;
    static_assert(Scope::windowMs==3000);
    for(int hz:{1,10,20,40}){
        Scope s;
        for(int i=0;i<=4*ticks;++i){
            const double y=.5+.5*std::cos(tau*hz*i/ticks);
            s.write((i+.1)/ticks,Scope::code(c,hz,y));
        }
        int down=0,prior=-1;double x=1.;
        const int mid=Scope::maximum/2;
        const int right=s.trace(4000,Scope::seconds,true,[&](double pos,int v){
            assert(pos<=x&&pos>=0.);x=pos;
            if(prior>mid&&v<=mid)++down;
            prior=v;
        },[](double,double,int,int){assert(false);});
        assert(right==int(Scope::maximum)&&x==0.&&down==3*hz);
    }
    for(int hz:{20,400}){
        Scope s;int down=0,prior=-1,bands=0;
        auto add=[&](int i){
            const int speed=i<3*ticks?hz:1;
            s.write((i+.1)/ticks,Scope::code(c,speed,.5+.5*std::cos(tau*speed*i/ticks)));
        };
        for(int i=0;i<=4*ticks;++i)add(i);
        s.trace(4000,Scope::seconds,true,[&](double pos,int v){
            if(prior>int(Scope::maximum/2)&&v<=int(Scope::maximum/2)){
                if(down==0)assert(std::abs(pos-(1.-.25/3.))<.004);
                if(down==1)assert(std::abs(pos-(2.-.25/20.)/3.)<.004);
                ++down;
            }
            prior=v;
        },[&](double l,double r,int lo,int hi){
            ++bands;assert(l==0.&&std::abs(r-2./3.)<.003&&lo==0&&hi==255);
        });
        assert(down==(hz==400?1:41)&&bands==(hz==400?1:0));
        for(int i=4*ticks+1;i<=6*ticks;++i)add(i);
        s.trace(6000,Scope::seconds,true,[](double,int){},[](double,double,int,int){assert(false);});
    }
    c.lo=.8;c.hi=.2;
    assert(Scope::code(c,400,.25)==(Scope::bandFlag|(51<<8)|204));
    c.hold=true;assert(!Scope::dense(c,400));c.hold=false;
    c.smooth=.01;assert(!Scope::dense(c,400));c.smooth=0.;
    c.jitter=.01;assert(!Scope::dense(c,400));c.jitter=0.;
    c.wave=Wave::Random;assert(!Scope::dense(c,400));
    std::puts("PASS  fixed 3 s display, 3/30/60/120 cycles, mixed speeds, 400 Hz density and reversed limits");
}

// A speed change must neither rescale a recorded interval nor extend
// the first point back in time. Check the timestamp of each left edge.
void slowdownHistory(){
    using namespace sml;
    unsigned inspected=0;
    for(int ticks:{96,192,384,960,1920,4800})for(auto wave:{Wave::Random,Wave::Sine}){
        Parameters p;p.set(Waveform,fromPlain(Waveform,int(wave)));
        p.set(Rate,1.);p.set(Boost,1.);p.set(Jitter,1.);
        Scope s;Motion m;Config c(p.snapshot());
        // Cross a 15-bit writer time stamp during the transition.
        const uint64_t offset=Scope::mask-11111u;
        std::vector<int> raw(20001,-1);
        const auto stride=std::max(1,ticks/60);
        for(int i=0;i<20*ticks;++i){
            if(i==10*ticks){p.set(Rate,rateN(.01));c=Config(p.snapshot());}
            double now=offset*.001+(i+.1)/ticks;
            const auto t=uint64_t(now*1000.);
            const int y=Scope::level(m.step(c,1./ticks,0.,120.,4.,false,false,0));
            s.write(now,y);
            raw[t-offset]=y;
            if(i%stride)continue;
            double x=1.;int left=-1;unsigned n=0;
            auto draw=[&](double position,int value){
                assert(position>=0&&position<=x&&value>=0&&value<=int(Scope::maximum));
                x=position;left=value;++n;
            };
            const double span=Scope::seconds;
            int last=s.trace(t,span,wave==Wave::Sine,draw);
            assert(last==y&&n<=2*(Scope::capacity)+3);
            if(i<10*ticks)continue;
            assert(x==0.); // A continuously open editor covers the full span.
            ++inspected;
            int actual=int(t-offset)-int(Scope::windowMs);
            bool observed=false;
            // Each 3 ms bucket retains its last real sample.
            for(int k=actual;k>=actual-45;--k)if(raw[k]==left){observed=true;break;}
            if(!observed){
                int ago=-999;for(int k=actual+30;k>actual-350;--k)if(raw[k]==left){ago=actual-k;break;}
                std::fprintf(stderr,"bad ticks=%d form=%d step=%d now=%llu actual=%d left=%d ageError=%d\n",ticks,int(wave),i,t,actual,left,ago);
            }
            assert(observed);
        }
        s.clear();s.write(5000.,17,1);
        double x=0.;
        s.trace(5000000,Scope::seconds,false,[&](double pos,int v){x=pos;assert(v==17);});
        assert(x==1.);
    }
    std::printf("PASS  400 to 0.1 Hz, 100%% Jitter, %u fixed-window frames, no false holds\n",inspected);
}

// Continuously alternate high and low rates, keep a view closed, re-open
// after several seconds. There is no history tied to a particular view.
// A real flurry of old Jitter at the left edge is allowed. Inventing an
// older time for a new sample or joining across an unseen gap is not.
void changingHistory(){
    using namespace sml;
    unsigned frames=0,changes=0,resumes=0;
    for(int ticks:{192,960,4800})for(unsigned w=0;w<waveCount;++w)for(int smooth:{0,1}){
        Parameters p;p.set(Waveform,w/8.);p.set(Boost,1.);p.set(Jitter,1.);
        p.set(Smooth,smooth?.19:0.);p.set(Steps,fromPlain(Steps,7));
        Scope s;Motion m;Config c(p.snapshot());
        const uint64_t base=Scope::mask-13911u;
        // The UI can observe an earlier tick in a millisecond before
        // coalescing replaces it, especially at 4800 ticks per second.
        std::vector<int> raw(30*ticks,-1);
        std::vector<int> rawTime(30*ticks,-1);
        const int stride=std::max(1,ticks/60);
        constexpr double speeds[]={400.,.1,400.,.0,270.,.24,40.,.7,400.,.01};
        int last=-1;
        for(int i=0;i<30*ticks;++i){
            const int j=i<9*ticks?0:(1+(i-9*ticks)*2/ticks)%10;
            if(j!=last){
                p.set(Rate,rateN(speeds[j]/10.));c=Config(p.snapshot());
                if(last>=0)++changes;
                last=j;
            }
            const double now=base*.001+(i+.1)/ticks;
            const auto t=uint64_t(now*1000.),elapsed=t-base;
            const int y=Scope::level(m.step(c,1./ticks,0.,120.,4.,false,false,0));
            s.write(now,Scope::code(c,c.rate,m.output));raw[i]=y;rawTime[i]=int(elapsed);
            if(i%stride)continue;
            const auto span=Scope::seconds;
            auto inspect=[&](bool full){
                double x=1.;int value=-1;unsigned n=0;
                int right=s.trace(t,span,smooth,[&](double pos,int v){
                    assert(pos>=0.&&pos<=x&&v>=0&&v<=int(Scope::maximum));
                    x=pos;value=v;++n;
                });
                assert(right==y&&n<=2*(Scope::capacity)+3);
                int expected=int(elapsed)-int(std::lround((1.-x)*span*1000.));
                assert(expected>=0);
                if(elapsed>=Scope::windowMs+10){
                    assert(x==0.);
                    if(!full)++resumes;
                }
                // For a clipped path its first vertex must have an exact
                // timestamp. A full path may start inside a held interval.
                bool valid=false;
                const int limit=x>0.?0:290;
                int k=std::min(i,(expected+1)*ticks/1000+1);
                for(;k>=0&&rawTime[k]>=expected-limit;--k)
                    if(rawTime[k]<=expected&&raw[k]==value){valid=true;break;}
                if(!valid)std::fprintf(stderr,"invalid edge w=%u smooth=%d full=%d ticks=%d at=%llu x=%.12f span=%.12f expected=%d got=%d\n",w,smooth,full,ticks,elapsed,x,span,expected,value);
                assert(valid);++frames;
            };
            inspect(true);
            if(elapsed>=15200&&elapsed<=20400)continue;
            inspect(false);
        }
    }
    assert(resumes>0);
    std::printf("PASS  all nine waveforms, %u Rate changes, %u rendered traces, %u full traces on secondary view\n",changes,frames,resumes);
}
