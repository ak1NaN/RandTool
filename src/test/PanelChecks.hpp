// Additional white-box checks complement the client-window tests run on
// the shipped DLL. These tests can inspect the menu items and repaint masks
// without driving a system-wide mouse, keyboard or dialog.
void menuTests(){
    assert(!FontMasks::acquire(530));
    std::vector<uint32_t> scratch(192*192);
    Raster page(scratch.data(),192,192,192,192);
    for(int zoom:reui::zoomValues)for(int dpi:{96,120,144,168,192,216,240,264,288}){
        const int px=scaled(reui::pointsAt(width,zoom),dpi/96.);
        std::weak_ptr<const FontMasks> weak;
        {
            auto first=FontMasks::acquire(px);
            assert(first&&FontMasks::acquire(px)==first);
            weak=first;
        }
        assert(weak.expired());
        auto masks=FontMasks::acquire(px);assert(masks);
        for(auto ink:{reui::dark.text,reui::light.text}){
            auto title=FontMasks::face(1.,true,ink);
            auto label=FontMasks::face(1.,false,ink);
            assert(masks->draw(page,title,'R',20.5,122,ink));
            assert(masks->draw(page,label,0xd7,20.75,122,ink));
        }
        for(auto ink:{reui::dark.cyan,reui::light.cyan,reui::light.off}){
            for(int i=44;i<=50;++i){
                auto numeric=FontMasks::face(i/50.,false,ink);
                for(unsigned c='0';c<='9';++c)
                    assert(masks->draw(page,numeric,c,20.+.1*(c-'0'),122,ink));
            }
        }
    }
    assert(seedNumber(L" \t０１２３４\u3000")==1234&&seedNumber(L"0")==0&&seedNumber(L"65535")==65535);
    for(auto bad:{L"",L" ",L"65536",L"000000",L"-1",L"x12",L"1.2",L"123a",L"1 2",L"\u4E00",L"６５５３６"})
        assert(seedNumber(bad)==-1);
    for(int i=0;i<65536;++i)assert(seedNumber(std::to_wstring(i))==i);
    for(int i=0;i<18;++i){
        Popup waves;waves.waveforms(Wave(i%9),1.+(i%5)*.25);
        assert(GetMenuItemCount(waves.handle)==9);
        for(unsigned k=0;k<waveCount;++k){
            assert(bool(GetMenuState(waves.handle,k+1,MF_BYCOMMAND)&MF_CHECKED)==(k==unsigned(i%9)));
            MENUITEMINFOW info{};info.cbSize=sizeof info;info.fMask=MIIM_BITMAP;
            assert(GetMenuItemInfoW(waves.handle,k+1,FALSE,&info)&&info.hbmpItem);
        }
        Popup prefs;prefs.appearance(150,i%2!=0,Theme::Dark);
        auto levels=GetSubMenu(prefs.handle,GetMenuItemCount(prefs.handle)-1);
        assert(levels&&GetMenuItemCount(levels)==7);
        for(int z:reui::zoomValues)assert(bool(GetMenuState(levels,ZoomBase+z,MF_BYCOMMAND)&MF_CHECKED)==(z==150));
        assert(GetMenuState(prefs.handle,SavePreset,MF_BYCOMMAND)==0);
        assert((GetMenuState(prefs.handle,DefaultFolder,MF_BYCOMMAND)!=0xffffffffu)==bool(i%2));
        Popup quick;quick.quick({L"C:\\A & B.rertpreset",L"C:\\Patch.rertpreset"},false,L"C:\\Patch.rertpreset");
        assert(GetMenuItemCount(quick.handle)==5);
        assert(GetMenuState(quick.handle,QuickBase+1,MF_BYCOMMAND)&MF_CHECKED);
    }
    for(unsigned id:{LoadSkin,LoadPreset,SavePreset,ChooseFolder}){
        Dialog picker;const auto status=picker.prepare(id,{});
        std::printf("File dialog setup %u = 0x%08lx\n",id,(unsigned long)status);
        assert(SUCCEEDED(status));
        FILEOPENDIALOGOPTIONS flags=0;assert(SUCCEEDED(picker.chooser->GetOptions(&flags)));
        assert((flags&FOS_FORCEFILESYSTEM)&&(flags&FOS_NOCHANGEDIR));
        if(id==SavePreset)assert(flags&FOS_OVERWRITEPROMPT);
        if(id==ChooseFolder)assert(flags&FOS_PICKFOLDERS);
    }
    std::puts("PASS  65536 Seed strings, nine wave icons, seven menu levels, file dialog setup");
}
void fileTests(){
    Theme theme=Theme::Dark;
    assert(parseSkin(R"({"theme":"l\u0069ght","format":"RE RAND Tool Skin 1"})",theme)&&theme==Theme::Light);
    for(auto wrong:{"","{}","[]","{\"theme\":\"dark\"}",
        R"({"theme":"dark","theme":"light"})",R"({"theme":"dark","format":"RE RAND Tool Skin 2"})",
        R"({"theme":"dark","format":"RE RAND Tool Skin 1","extra":0})",
        R"({"theme":"dark","format":"RE RAND Tool Skin 1"}!)"}){
        assert(!parseSkin(wrong,theme)&&theme==Theme::Light);
    }
    assert(!parseSkin(std::string(1025,' '),theme));
    assert(!localPath(L"relative.rertpreset")&&!localPath(L"C:\\root\\x:child")&&!localPath(L"\\\\.\\pipe\\random"));
    const auto dir=absolute(format(L"UI-files-%08lx-%08lx",GetCurrentProcessId(),GetTickCount()).c_str());
    assert(CreateDirectoryW(dir.c_str(),nullptr));
    Library settings;
    assert(settings.configured.empty());assert(Library::usable(dir));assert(settings.choose(dir));
    assert(Library().configured==dir&&Library().folder(true)==dir);
    Parameters p;
    p.set(Seed,fromPlain(Seed,41612));p.set(Repeat,1.);
    const Path a=join(dir,L"旋钮 2.rertpreset"),b=join(dir,L"旋钮 11.rertpreset");
    const Preset original=Preset::capture(p);
    assert(savePreset(a,original)&&savePreset(b,original));
    assert(!savePreset(join(dir,L"wrong.ext"),original));
    auto list=Library().presets();assert(list.size()==2&&list[0]==a&&list[1]==b);
    Preset readBack;assert(readPreset(a,readBack)&&readBack.encode()==original.encode());
    p.set(Depth,.33);const auto next=Preset::capture(p);
    assert(savePreset(a,next)&&readPreset(a,readBack)&&readBack.encode()==next.encode());
    const auto record=readBack.encode();
    for(unsigned i=0;i<record.size();++i){
        auto corrupted=record;corrupted[i]^=1;
        assert(!Preset::decode(corrupted.data(),corrupted.size(),readBack));
        assert(!Preset::decode(record.data(),i,readBack));
        assert(readBack.encode()==record);
    }
    assert(DeleteFileW(a.c_str())&&DeleteFileW(b.c_str()));
    assert(RemoveDirectoryW(dir.c_str()));
    assert(Library().folder(true).empty()&&GetFileAttributesW(dir.c_str())==INVALID_FILE_ATTRIBUTES);
    assert(!settings.choose(dir)&&settings.choose({})&&Library().configured.empty());
    std::puts("PASS  bounded skins, atomic preset replacement, corrupt files, missing drives, folder preference, Unicode paths");
}
void zoomTests(){
    Host host{};
    TestWindow parent;
    Editor e(&host,20);e.display(parent.h);assert(e.panel);
    auto p=e.panel;
    assert(get(&e,Waveform)==8192&&get(&e,Seed)==67);
    e.edit(Waveform,0);
    const auto dirty=host.dirty;
    int previous=150;
    for(const int z:reui::zoomValues){
        const int sizeEvents=host.resizes;
        p->action(ZoomBase+z);p->action(ZoomBase+z);
        assert(host.resizes==sizeEvents+int(previous!=z)&&e.zoomPercent==z&&host.dirty==dirty);
        previous=z;
        for(double dpi:{1.,1.25,1.5,1.75,2.,2.25,2.5,2.75,3.}){
            Editor::resizeTo(e,z,dpi);
            const int w=scaled(reui::pointsAt(width,z),dpi),h=scaled(reui::pointsAt(height,z),dpi);
            RECT rect{};assert(GetClientRect(e.editor,&rect)&&rect.right==w&&rect.bottom==h);
            assert(p->pixelWidth==w&&p->pixelHeight==h);
            Mouse mouse{e.editor};
            mouse.tap(355,67,false,true);
            HWND edit=p->field;assert(edit&&p->typing&&GetFocus()==edit);
            assert(SetWindowTextW(edit,L"65535"));RECT area{};assert(GetClientRect(edit,&area));
            auto dc=GetDC(edit);
            auto prior=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(edit,WM_GETFONT,0,0)));
            SIZE digits{};assert(GetTextExtentPoint32W(dc,L"65535",5,&digits));
            if(digits.cx+MulDiv(2,w,528)>area.right||digits.cy>area.bottom+1)
                std::printf("Text fit at %d%% / %.2fx: %ld x %ld in %ld x %ld\n",z,dpi,digits.cx,digits.cy,area.right,area.bottom);
            assert(digits.cx+MulDiv(2,w,528)<=area.right&&digits.cy<=area.bottom+1);
            SelectObject(dc,prior);ReleaseDC(edit,dc);
            p->seedKey(VK_ESCAPE);assert(!p->typing&&get(&e,Seed)==67);
            mouse.send(WM_LBUTTONDOWN,244,324,MK_LBUTTON);
            assert(p->focus==1&&p->drag==1);mouse.send(WM_LBUTTONUP,244,324);
            assert(p->focus==1&&p->drag==-1);
            mouse.tap(120,17);assert(p->focus==-1);
            assert(p->surface->pixels);
            if(dpi==1.0)mouse.capture(format(L"Zoom%d.png",z).c_str());
        }
    }
    const int events=host.resizes;
    Mouse mouse{e.editor};
    mouse.send(WM_LBUTTONDOWN,525,381,MK_LBUTTON);
    for(int i=0;i<1024;++i)mouse.send(WM_MOUSEMOVE,525+i%211,381+i%175,MK_LBUTTON);
    mouse.send(WM_LBUTTONUP,688,527);
    assert(host.resizes==events&&get(&e,Depth)==65536);
    mouse.drag(247,329,54);assert(get(&e,Depth)<65536);
    e.display(nullptr);assert(!p->attached&&!p->runtime&&!p->window);
    e.display(parent.h);assert(e.panel&&e.panel->percent==300&&e.zoomPercent==300);
    e.panel->action(ZoomBase+125);e.panel->action(ZoomBase+126);assert(e.zoomPercent==125);
    e.panel->action(Initialize);assert(get(&e,Depth)==65536&&e.zoomPercent==125);
    assert(get(&e,Waveform)==8192&&get(&e,Seed)==67&&get(&e,Repeat)==0);
    e.panel->action(LightTheme);assert(e.panel->theme==Theme::Light&&Settings().theme.load()==Theme::Light);
    e.panel->action(LightTheme);assert(Settings().theme.load()==Theme::Dark);
    std::puts("PASS  63 DPI/Zoom combinations, Seed size, focus, defaults, theme, 1024 no-grip drag events and editor reopen");
}
void frameTests(){
    Host host{};
    TestWindow parent;
    Editor e(&host,20);e.display(parent.h);assert(e.panel);
    auto p=e.panel;
    auto snap=[&](){return std::vector<uint32_t>(p->surface->pixels,p->surface->pixels+size_t(p->pixelWidth)*p->pixelHeight);};
    auto compare=[&](const char* what){
        auto partial=snap();p->update(true);auto entire=snap();
        if(partial!=entire){
            int minX=p->pixelWidth,minY=p->pixelHeight,maxX=0,maxY=0,count=0,peak=0;
            for(size_t i=0;i<partial.size();i++)if(partial[i]!=entire[i]){
                int x=int(i%p->pixelWidth),y=int(i/p->pixelWidth);
                minX=std::min(x,minX);minY=std::min(y,minY);maxX=std::max(x,maxX);maxY=std::max(y,maxY);
                for(auto shift:{0,8,16})peak=std::max(peak,std::abs(int((partial[i]>>shift)&255)-int((entire[i]>>shift)&255)));
                ++count;
            }
            std::printf("Damage comparison %s at %d x %d: %d pixels at (%d,%d) to (%d,%d), max %d\n",
                what,p->pixelWidth,p->pixelHeight,count,minX,minY,maxX,maxY,peak);
        }
        assert(partial==entire);
    };
    for(int z:reui::zoomValues){
        for(double dpi:{1.,1.25,2.}){
            Editor::resizeTo(e,z,dpi);
            e.edit(Waveform,fromPlain(Waveform,1));e.edit(Rate,rateN(1));e.edit(Depth,1.);e.edit(Offset,.5);p->update(true);
            e.edit(Rate,rateN(20));p->update();compare("Rate");
            e.edit(Depth,.26);p->update();compare("Depth");
            e.edit(Offset,.13);p->update();compare("Offset");
            p->pendingClear=true;p->update();compare("Clear");
            p->pendingClear=false;p->update();compare("Cancel");
            p->focus=0;p->update();e.edit(Rate,rateN(.01));p->update();compare("focused");
            p->focus=-1;p->update();
            e.setRun(true);
            for(int i=0;i<621;i++)e.NewTick();
            p->update();
            for(int i=0;i<12;i++){e.NewTick();p->update();}
            compare("playing");
            e.setRun(false);e.NewTick();p->update();
        }
    }
    std::puts("PASS  partial and full repaints agree for 7 zooms at 3 DPIs");
    p->action(Initialize);
    Editor::resizeTo(e,150,2.);
    Mouse mouse{e.editor};
    p->update(true);mouse.capture(L"Default2x.png");
    set(&e,Waveform,0);set(&e,Seed,12345);set(&e,Repeat,65536);p->update(true);mouse.capture(L"RandomDark2x.png");
    p->action(LightTheme);mouse.capture(L"RandomLight2x.png");p->action(LightTheme);
    p->action(Initialize);
    e.edit(Waveform,fromPlain(Waveform,1));p->update();mouse.capture(L"Sine1.png");
    e.edit(Boost,1);e.edit(Rate,rateN(2));p->update();mouse.capture(L"Sine20.png");
    e.edit(Boost,0);e.edit(Rate,rateN(1));e.edit(WaveShape,.7);e.edit(Steps,fromPlain(Steps,6));
    p->focus=8;p->update();mouse.capture(L"SineSteps.png");
    p->focus=-1;p->action(Initialize);e.edit(Waveform,fromPlain(Waveform,7));
    fl::TimeSig ts{16,4,96};
    e.Dispatcher(fl::SetTimeSig,0,Word(&ts));e.Dispatcher(fl::SetSampleRate,0,48000);
    e.Dispatcher(fl::SetSamplesPerTick,0,bits(250.f));e.ProcessEvent(0,bits(120.f),0);
    e.setRun(true);
    for(int i=0;i<832;i++)e.NewTick();
    using Clock=std::chrono::steady_clock;
    for(int z:{100,150,300}){
        Editor::resizeTo(e,z,1.);
        for(int pattern:{0,1,2,3,4}){
            e.edit(Waveform,fromPlain(Waveform,pattern==0?0:pattern==1?7:1));
            e.edit(Rate,rateN(pattern<3?1:pattern==3?20:40));e.edit(Boost,pattern==4);
            for(int i=0;i<665;i++)e.NewTick();p->update(true);
            std::array<double,120> us{};
            for(auto& t:us){
                for(int k=0;k<3;k++)e.NewTick();
                const auto begin=Clock::now();p->update();
                t=std::chrono::duration<double,std::micro>(Clock::now()-begin).count();
            }
            std::sort(us.begin(),us.end());
            std::printf("BENCH  Zoom %d case %d, partial UI update median %.1f us, p95 %.1f us\n",z,pattern,us[60],us[114]);
        }
    }
    p->action(Initialize);
    e.edit(Waveform,0);e.edit(Jitter,1);e.edit(Boost,1);e.edit(Rate,1);
    for(int i=0;i<640;i++)e.NewTick();p->update();
    e.edit(Boost,0);e.edit(Rate,rateN(.1));
    for(int i=0;i<320;i++)e.NewTick();p->update();mouse.capture(L"RateTransition.png");
    e.setRun(false);e.NewTick();p->update();
    for(int i=0;i<1024;i++)SendMessageW(p->window,WM_TIMER,uiTimer,0);
    assert(p->period==120);
    std::puts("PASS  scope after abrupt slowdown, timer backs off under hidden parent");
}
