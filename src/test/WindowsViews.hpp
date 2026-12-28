// Real Win32 child windows under a hidden test parent. No desktop capture,
// injected user input or access to windows owned by other applications.
HWND fixtureWindow(){
    HWND w=CreateWindowExW(WS_EX_TOOLWINDOW,L"STATIC",L"RAND fixture",WS_POPUP,
                           0,0,1200,900,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(w&&!IsWindowVisible(w));return w;
}
void windowLifetime(Factory make){
    Host h{};
    auto exercise=[&](int n){
        for(int i=0;i<n;++i){
            HWND root=fixtureWindow();
            Handle fx(make(&h,20));
            fx->Dispatcher(fl::ShowEditor,0,Word(root));
            HWND current=fx->editor;
            assert(current&&GetParent(current)==root&&GetWindow(root,GW_CHILD)==current);
            assert((GetClassLongPtrW(current,GCL_STYLE)&CS_DBLCLKS)!=0);
            RECT rect{};assert(GetClientRect(current,&rect));
            assert(rect.right>=480&&rect.bottom==sml::zoom::proportional(rect.right));
            if(i%4==0){
                fx->Dispatcher(fl::ShowEditor,0,0);
                assert(!fx->editor&&!IsWindow(current)&&!GetWindow(root,GW_CHILD));
            }else if(i%4==1){
                assert(DestroyWindow(root));root=nullptr;
                assert(!IsWindow(current)&&!fx->editor);
                fx->Dispatcher(fl::ShowEditor,0,0);
                assert(!fx->editor);
            }else if(i%4==2){
                fx->Dispatcher(fl::ShowEditor,0,Word(root));
                assert(fx->editor&&GetWindow(root,GW_CHILD)==fx->editor);
                assert(!GetWindow(fx->editor,GW_HWNDNEXT));
            }
            fx.reset();if(root){assert(!GetWindow(root,GW_CHILD));assert(DestroyWindow(root));}
        }
    };
    exercise(4);
    const auto gdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    const auto user=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
    exercise(48);
    const auto g2=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    const auto u2=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
    std::printf("Win32 DLL lifecycle: 48 cycles, GDI %lu -> %lu, USER %lu -> %lu\n",gdi,g2,user,u2);
    assert(g2<=gdi+2&&u2<=user+2);
}
void windowsViews(){
    using namespace sml;
    using namespace sml::win;
    assert(seedNumber(L" \t０１２３４\u3000")==1234&&seedNumber(L"0")==0&&seedNumber(L"65535")==65535);
    for(auto bad:{L"",L" ",L"65536",L"000000",L"-1",L"x12",L"1.2",L"123a",L"1 2",L"\u4E00",L"６５５３６"})
        assert(seedNumber(bad)==-1);
    for(int k=0;k<65536;++k)assert(seedNumber(std::to_wstring(k))==k);
    HWND root=fixtureWindow();
    Host h{};Editor p(&h,20),other(&h,40);
    p.display(root);assert(p.panel&&p.panel->window&&p.panel->window==p.editor);
    auto keep=p.panel;auto& ui=*keep;
    auto seed=[&](){return int(plain(Seed,p.knobs.get(Seed)));};
    const auto second=other.knobs.get(Seed);
    auto click=[&](int x,int y,bool twice=false,bool right=false){
        ui.focusPanel(x,y,right);ui.down(x,y,twice,right);ui.up(x,y,right);ui.update();
    };
    auto begin=[&](){
        const int current=seed(),before=h.edits;
        click(36,222);assert(!ui.typing&&seed()==current&&before==h.edits);
        click(36,222,true);assert(ui.field&&ui.typing&&ui.seedText()==current);
        assert(GetFocus()==ui.field&&seed()==current&&before==h.edits);
        DWORD range=Edit_GetSel(ui.field);
        assert(LOWORD(range)==0&&HIWORD(range)==GetWindowTextLengthW(ui.field));
    };
    auto type=[&](const wchar_t* s){assert(ui.typing&&SetWindowTextW(ui.field,s));};
    click(42,58,false,true);assert(ui.pendingClear);
    assert(events(ui.window,WM_GETDLGCODE,VK_ESCAPE,0,panelSubclass,DWORD_PTR(&ui))&DLGC_WANTMESSAGE);
    events(ui.window,WM_KEYDOWN,VK_ESCAPE,0,panelSubclass,DWORD_PTR(&ui));
    assert(!ui.pendingClear&&!h.kills);
    const auto start=read(&p);
    begin();type(L"６５５３５");ui.seedKey(VK_RETURN);
    assert(seed()==65535&&!ui.typing&&h.edits==1);
    begin();type(L"65612");ui.seedKey(VK_RETURN);
    assert(ui.invalid&&ui.typing&&seed()==65535&&h.edits==1);
    type(L" 42 ");assert(!ui.invalid);ui.seedKey(VK_ESCAPE);
    assert(!ui.typing&&seed()==65535&&h.edits==1);
    begin();type(L"0");ui.seedKey(VK_TAB);
    assert(seed()==0&&!ui.typing&&h.edits==2);
    begin();type(L"12345");click(140,15);assert(seed()==12345&&h.edits==3);
    begin();type(L"1");click(100,222);assert(seed()!=12345&&h.edits==4);
    begin();type(L"22");set(&p,Seed,55);ui.seedKey(VK_RETURN);
    assert(!ui.typing&&seed()==55&&h.edits==4);
    begin();type(L"125");apply(&p,start);ui.update();assert(!ui.typing&&seed()==13);
    begin();type(L"51");set(&p,Waveform,8192);ui.update();
    assert(!ui.typing&&seed()==13&&p.knobs.active()==Wave::Sine);
    apply(&p,start);ui.update();
    assert(other.knobs.get(Seed)==second&&h.kills==0);
    std::puts("PASS  Win32 inline Seed, full-width digits, Enter/Tab/Esc, draft vs arrow, host automation and presets");
    const CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    auto render=[&](const std::wstring& path,int w=960){
        Gdiplus::Bitmap b(w,zoom::proportional(w),PixelFormat32bppPARGB);
        auto v=p.knobs.snapshot();Config c(v);
        {Canvas cv(&b,ui.fonts.get());cv.full(p,v,c,ui.status(c),false,ui.pendingClear);}
        auto color=[&](int x,int y){Gdiplus::Color sample;
            assert(b.GetPixel(x*w/480,y*w/480,&sample)==Gdiplus::Ok);
            return sample.GetValue()&0xffffff;};
        assert(color(290,13)==header&&color(145,78)==graph&&color(354,341)==body);
        if(hasSeed(c.wave))assert(color(71,191)==(c.repeat?yellow:graph));
        assert(b.Save((path+L".png").c_str(),&png)==Gdiplus::Ok);
    };
    auto choose=[&](Menu m,int option){ui.selectMode(m,option,p.revision.load());ui.update();};
    const unsigned stamp=p.revision.load();
    apply(&p,start);ui.selectMode(Menu::Waveform,2,stamp);ui.update();
    assert(p.knobs.active()==Wave::Random);
    assert(!ui.Logic::down(33,56,false,false)&&ui.Logic::up(33,56,false)==Menu::Waveform);
    for(unsigned i=0;i<waveCount;i++){
        const Wave wave=Wave(i);
        choose(Menu::Waveform,i);assert(p.knobs.active()==wave);
        Popup menu;assert(menu.handle);
        menu.modes(p,Menu::Waveform,1.+.25*(i%6));assert(GetMenuItemCount(menu.handle)==int(waveCount));
        for(unsigned j=0;j<waveCount;j++){
            wchar_t entry[64]{};
            MENUITEMINFOW opt{};opt.cbSize=sizeof(opt);opt.fMask=MIIM_STATE|MIIM_BITMAP|MIIM_STRING;
            opt.dwTypeData=entry;opt.cch=63;
            assert(GetMenuItemInfoW(menu.handle,j+1,FALSE,&opt));
            assert(((opt.fState&MFS_CHECKED)!=0)==(i==j)&&entry==ascii(waves[j]));
            DIBSECTION bits{};assert(opt.hbmpItem&&GetObjectW(opt.hbmpItem,sizeof bits,&bits)==sizeof bits);
            const auto* px=static_cast<const DWORD*>(bits.dsBm.bmBits);
            int visible=0;for(int k=0;k<bits.dsBm.bmWidth*bits.dsBm.bmHeight;++k)visible+=px[k]>>24?1:0;
            assert(visible>8);
        }
        render(ascii(waves[i]));
        if(hasSeed(wave)){
            assert(!Config(p.knobs.snapshot()).repeat);
            click(95,197);assert(Config(p.knobs.snapshot()).repeat);
            if(i==0){render(L"Repeat");render(L"Minimum",384);}
            auto triggers=p.retrigger.load();
            p.Dispatcher(fl::SetPlaying,0,1);ui.update();assert(ui.lastRepeatPlaying);
            click(448,321);assert(p.retrigger.load()==triggers);
            p.Dispatcher(fl::SetPlaying,0,0);ui.update();assert(!ui.lastRepeatPlaying);
            click(448,321);assert(p.retrigger.load()==triggers+1);
            click(95,197);assert(!Config(p.knobs.snapshot()).repeat);
            begin();ui.seedKey(VK_ESCAPE);
        }else if(wave==Wave::Sine){
            assert(!ui.Logic::down(100,222,false,false)&&ui.Logic::up(100,222,false)==Menu::Alignment);
            for(int j=0;j<4;++j){
                choose(Menu::Alignment,j);assert(phaseChoice(p.knobs.get(Phase))==j);
                Popup phasesMenu;phasesMenu.modes(p,Menu::Alignment,1.);
                assert(GetMenuItemCount(phasesMenu.handle)==4);
                assert(GetMenuState(phasesMenu.handle,j+1,MF_BYCOMMAND)&MF_CHECKED);
            }
            p.edit(Phase,.035);assert(phaseChoice(p.knobs.get(Phase))<0);p.edit(Phase,0);
        }else{
            Id id=wave==Wave::Square?PulseWidth:Skew;
            const auto original=p.knobs.get(id);ui.down(56,222,false);assert(ui.drag==display::dialCount);
            ui.move(83,false);ui.up(56,83,false);
            assert(p.knobs.get(id)==1.);
            ui.Logic::wheel(30,224,-1,false);assert(p.knobs.get(id)<1.);
            click(38,221,true);assert(p.knobs.get(id)==original);
        }
    }
    assert(!h.kills&&p.lane==0&&other.lane==1&&other.knobs.get(Seed)==second);
    std::puts("PASS  9 menu labels, active checks and nonempty icons, alignment, shape, pulse, Repeat and retrigger");
    apply(&p,start);ui.update();
    begin();type(L"4096");
    for(int size:{384,480,720,960,1200,1920,2880}){
        const double factor=size<=960?1.:size/960.;
        Editor::resizeTo(p,size,factor);RECT bounds{};
        assert(ui.pixelWidth==size&&ui.typing&&ui.seedText()==4096&&GetClientRect(ui.field,&bounds));
        RECT outer{};GetWindowRect(ui.field,&outer);
        assert(bounds.right==MulDiv(62,size,480)-2*ui.rim());
        assert(bounds.bottom==MulDiv(21,size,480)-2*ui.rim());
        HDC dc=GetDC(ui.field);
        auto previous=SelectObject(dc,ui.fieldFont);
        SIZE digits{};assert(GetTextExtentPoint32W(dc,L"65535",5,&digits));
        assert(digits.cx+MulDiv(3,size,480)<=bounds.right&&digits.cy<=bounds.bottom+1);
        SelectObject(dc,previous);ReleaseDC(ui.field,dc);
        assert(outer.right-outer.left==MulDiv(62,size,480));
        assert(ui.xAt(MulDiv(36,size,480))>=35);
        POINT cursor{MulDiv(217,size,480),MulDiv(296,size,480)};
        assert(ClientToScreen(ui.window,&cursor));
        // Exercise the handler itself. No messages are posted to the desktop.
        auto old=p.knobs.get(Depth);
        events(ui.window,WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA),MAKELPARAM(cursor.x,cursor.y),
               panelSubclass,DWORD_PTR(&ui));
        assert(p.knobs.get(Depth)<old);
        p.edit(Depth,old);
    }
    ui.seedKey(VK_RETURN);assert(seed()==4096&&h.resizes>0);
    auto ids=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    for(int i=0;i<85;i++){
        Popup menu;menu.modes(p,Menu::Waveform,1.);
        begin();ui.seedKey(VK_ESCAPE);
    }
    assert(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)<=ids+2);
    begin();type(L"331");p.display(nullptr);
    assert(!ui.runtime&&!ui.field&&!ui.attached&&!ui.window&&!ui.typing&&seed()==4096);
    ui.selectMode(Menu::Waveform,3,0);assert(p.knobs.active()==Wave::Random);
    assert(!p.editor&&DestroyWindow(root));
    std::puts("PASS  DPI, live resize while typing, popup and font lifetimes, view closure cancels edits");
}
