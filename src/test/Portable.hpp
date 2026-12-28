// Extra release checks. No audio hardware, FL Studio or input simulation.
void portableChecks(){
    using namespace sml;
    using namespace sml::win;
    static_assert(paintInterval(true,true,480)==15);
    static_assert(paintInterval(true,true,1440)==30);
    static_assert(paintInterval(false,true,480)==60);
    static_assert(paintInterval(true,false,480)==120);
    // Scale from physical pixels to the original 480 x 350 hit regions.
    Host host{};Editor e(&host,10);Panel panel(&e);
    for(double dpi:{1.,1.25,1.5,1.75,2.,2.25,2.5,3.}){
        for(int w:{384,480,960}){
            panel.pixelWidth=zoom::scaled(w,dpi);
            panel.pixelHeight=zoom::proportional(panel.pixelWidth);
            auto locate=[&](display::Box r){
                int x=(r.x+r.w/2)*panel.pixelWidth/int(width);
                int y=(r.y+r.h/2)*panel.pixelHeight/int(height);
                return POINT{panel.xAt(x),panel.yAt(y)};
            };
            for(int i=0;i<buttonCount;++i){
                POINT pt=locate(buttons[i]);
                assert(hit(buttons,pt.x,pt.y)==i);
            }
            for(int i=0;i<display::dialCount;++i){
                POINT pt=locate(display::dials[i]);
                assert(hit(display::dials,pt.x,pt.y)==i);
            }
        }
    }
    // Verify drawing at and around the 20-bit scope timestamp rollover.
    Scope s;
    for(uint64_t i=1;i<=16;++i){
        const auto wrap=i*uint64_t(Scope::mask+1u);
        for(uint64_t ms=wrap-20000;ms<=wrap+20000;ms+=5){
            int v=int(((ms/5)*47)%(Scope::maximum+1));
            s.write(double(ms)/1000.,v,1);
            if(ms%160)continue;
            int n=0;double last=1.;
            int right=s.trace(ms,.75,false,[&](double x,int y){
                assert(x>=0.&&x<=last&&y>=0&&y<=Scope::maximum);
                last=x;++n;
            });
            assert(v==right&&n>=2&&size_t(n)<=panel.fonts->points.size());
        }
    }
    printf("PASS  refresh intervals, 24 sizes, 408 hit locations, 16 scope clock wraps\n");
}
