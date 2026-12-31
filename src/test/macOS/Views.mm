#import <AppKit/AppKit.h>
#define RAND_APPKIT_CHECKS 1
#include "Checks.cpp"
#include "../../macOS/Draw.hpp"

@interface NSView (CheckRANDToolView)
-(NSMenu*)settingsMenu;
-(NSMenu*)presetMenu;
-(BOOL)savePresetURL:(NSURL*)url;
-(BOOL)loadPresetURL:(NSURL*)url;
-(BOOL)selectPresetFolder:(NSURL*)folder;
-(NSURL*)presetFolder;
-(BOOL)applySkinURL:(NSURL*)url;
-(NSMenu*)waveMenu;
-(void)refresh:(BOOL)force;
@end
#include "FileChecks.hpp"
namespace {
void checkZoomGeometry(){
    using namespace sml;
    // Pixel rounding must preserve partial painting at all offered zooms.
    static_assert(zoom::normal==150&&zoom::supported(150)&&!zoom::supported(166));
    for(int z:reui::zoomValues)for(int scale:{1,2}){
        const double x=reui::pointsAt(width,z)*scale/double(width);
        const double y=reui::pointsAt(height,z)*scale/double(height);
        for(auto r:{mac::waveBounds,mac::mapBounds,mac::dialBounds[0],mac::dialBounds[1],mac::dialBounds[2]}){
            const double l=std::floor(NSMinX(r)*x)/x,t=std::floor(NSMinY(r)*y)/y;
            const double b=std::ceil(NSMaxY(r)*y)/y,right=std::ceil(NSMaxX(r)*x)/x;
            assert(mac::inside(NSMakeRect(l,t,right-l,b-t),r));
        }
    }
    assert(!mac::inside(NSMakeRect(0,0,width,height),mac::waveBounds));
    Values a{},b{};
    for(auto id:{Rate,Division,Depth,Offset}){
        b=a;b[id]=.5;
        assert(mac::changedDials(a,b)==(id==Depth?2u:id==Offset?4u:1u));
    }
    b[Rate]=b[Depth]=.25;assert(mac::changedDials(a,b)==7);
    b[Steps]=.5;assert(!mac::changedDials(a,b));
    std::puts("PASS  menu zoom values, dial masks and 1x/2x dirty regions");
}
void checkSeedBaseline(NSView* view,NSTextField* field){
    auto* editor=(NSTextView*)field.currentEditor;
    auto* layout=editor.layoutManager;
    assert(layout&&editor.string.length>0);
    [layout ensureLayoutForTextContainer:editor.textContainer];
    const auto line=[layout lineFragmentRectForGlyphAtIndex:0 effectiveRange:nil];
    auto point=[layout locationForGlyphAtIndex:0];
    point.y+=editor.textContainerOrigin.y+NSMinY(line)-.5*editor.font.capHeight;
    const auto center=[view convertPoint:point fromView:editor];
    const auto box=[view convertRect:field.bounds fromView:field];
    assert(std::abs(center.y-NSMidY(box))<=1.6);
    const auto range=[layout glyphRangeForTextContainer:editor.textContainer];
    const auto ink=[layout boundingRectForGlyphRange:range inTextContainer:editor.textContainer];
    assert(ink.size.width<=field.bounds.size.width&&range.length==editor.string.length);
}
void preview(NSView* v,NSString* path,bool light=false,bool off=false){
    [v refresh:YES];
    NSBitmapImageRep* rep=[v bitmapImageRepForCachingDisplayInRect:v.bounds];assert(rep);
    [v cacheDisplayInRect:v.bounds toBitmapImageRep:rep];
    auto png=[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    assert(png.length>3000&&[png writeToFile:path atomically:YES]);
    auto check=[&](double x,double y,int color){
        NSUInteger pixel[5]={};
        [rep getPixel:pixel atX:NSInteger(rep.pixelsWide*x/528.) y:NSInteger(rep.pixelsHigh*y/384.)];
        assert(rep.bitsPerSample==8&&rep.samplesPerPixel>=3);
        const auto* p=pixel+((rep.bitmapFormat&NSBitmapFormatAlphaFirst)?1:0);
        const double channels[]={p[0]/255.,p[1]/255.,p[2]/255.};
        if(color==0xffc000){
            assert(channels[0]>.85&&channels[1]>.62&&channels[1]<.85&&channels[2]<.4);return;
        }
        for(int i=0;i<3;++i)if(std::abs(channels[i]*255.-((color>>((2-i)*8))&255))>=4.){
            std::fprintf(stderr,"%s %.0f %.0f got %.2f %.2f %.2f expected %06x\n",path.UTF8String,x,y,channels[0],channels[1],channels[2],color);
            assert(false);
        }
    };
    check(278,16,light?0xbcbcbc:0x686868);check(200,84,light?0x242424:0x202020);
    check(388,371,light?0xa6a6a6:0x4f4f4f);check(23,21,off?0x888888:0xffc000);
    check(513,370,light?0xa6a6a6:0x4f4f4f);
    // The title must stay empty between the ID and icons while running.
    for(int y=9;y<34;++y)for(int x=294;x<420;++x)
        check(x,y,light?0xbcbcbc:0x686868);
}
void checkUI(Factory factory){
    using namespace sml;
    NSWindow* window=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,1000,800)
        styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    window.releasedWhenClosed=NO;
    NSView* parent=window.contentView;
    Host h{};
    Handle a(factory(&h,20)),b(factory(&h,40));
    Fx* f=a.get();
    auto show=[&](){
        f->Dispatcher(fl::ShowEditor,0,Word((__bridge void*)parent));
        NSView* root=(__bridge NSView*)f->editor;
        assert(root.superview==parent&&parent.subviews.count==1&&root.subviews.count==1);
        NSView* view=root.subviews.firstObject;
        assert(view.isFlipped&&NSEqualSizes(root.bounds.size,view.frame.size));return view;
    };
    auto hide=[&](){f->Dispatcher(fl::ShowEditor,0,0);assert(!f->editor&&parent.subviews.count==0);};
    NSView* view=show();
    auto send=[&](NSEventType t,double x,double y,int clicks=1,NSEventModifierFlags flags=0){
        NSPoint loc=[view convertPoint:NSMakePoint(x,y) toView:nil];
        NSEvent* e=[NSEvent mouseEventWithType:t location:loc modifierFlags:flags timestamp:NSProcessInfo.processInfo.systemUptime
            windowNumber:window.windowNumber context:nil eventNumber:0 clickCount:clicks pressure:1];
        switch(t){
            case NSEventTypeLeftMouseDown:[view mouseDown:e];break;
            case NSEventTypeLeftMouseUp:[view mouseUp:e];break;
            case NSEventTypeLeftMouseDragged:[view mouseDragged:e];break;
            case NSEventTypeRightMouseDown:[view rightMouseDown:e];break;
            case NSEventTypeRightMouseUp:[view rightMouseUp:e];break;
            default:assert(false);
        }
    };
    auto click=[&](int x,int y,bool right=false,int clicks=1){
        send(right?NSEventTypeRightMouseDown:NSEventTypeLeftMouseDown,x,y,clicks);
        send(right?NSEventTypeRightMouseUp:NSEventTypeLeftMouseUp,x,y,clicks);
    };
    auto press=[&](int key,bool right=false){
        auto box=mac::buttons[key];click(box.x+box.w/2,box.y+box.h/2,right);
    };
    assert(view.frame.size.width==396&&view.frame.size.height==288);
    preview(view,@"Panel.png");
    assert(get(f,Waveform)==8192&&get(f,Seed)==67);
    const auto factoryState=dump(f);click(142,16);
    assert(factoryState==dump(f)&&!h.dirty);
    auto sub=[&](NSString* name){NSMenu* m=[view.settingsMenu itemWithTitle:name].submenu;assert(m);return m;};
    auto selectZoom=[&](int z){
        auto* menu=sub(@"Zoom");
        assert(menu.numberOfItems==7);
        const auto index=[menu indexOfItemWithTag:z];assert(index>=0);
        const int before=h.resizes;
        const bool change=view.frame.size.width!=264*z/100;
        [menu performActionForItemAtIndex:index];
        assert(h.resizes==before+int(change));
        assert(NSEqualSizes(view.frame.size,NSMakeSize(264*z/100,192*z/100)));
        NSView* root=(__bridge NSView*)f->editor;
        assert(NSEqualSizes(root.bounds.size,view.frame.size));
        assert(std::abs(view.bounds.size.width-528.)<1e-8&&std::abs(view.bounds.size.height-384.)<1e-8);
        auto* updated=sub(@"Zoom");
        for(int i=0;i<7;++i){
            NSMenuItem* item=[updated itemAtIndex:i];
            assert(item.tag==reui::zoomValues[i]);
            assert(([item.title isEqualToString:[NSString stringWithFormat:@"%d%%",reui::zoomValues[i]]]));
            assert((item.state==NSControlStateValueOn)==(item.tag==z));
        }
    };
    auto toggleTheme=[&](){
        NSMenu* menu=view.settingsMenu;NSInteger i=[menu indexOfItemWithTitle:@"Light Theme"];assert(i>=0);
        [menu performActionForItemAtIndex:i];
    };
    preview(view,@"Title.png");
    assert([[NSData dataWithContentsOfFile:@"Panel.png"] isEqual:[NSData dataWithContentsOfFile:@"Title.png"]]);
    assert([view.settingsMenu itemWithTitle:@"Light Theme"].state==NSControlStateValueOff);
    toggleTheme();preview(view,@"Light.png",true);
    hide();view=show();assert([view.settingsMenu itemWithTitle:@"Light Theme"].state==NSControlStateValueOn);
    toggleTheme();
    for(int z:reui::zoomValues){
        selectZoom(z);selectZoom(z);
        const int before=h.resizes;
        click(518,374,false,2);click(100,16,false,2);
        assert(h.resizes==before&&view.frame.size.width==264*z/100);
        if(z==100||z==300)preview(view,[NSString stringWithFormat:@"Zoom%d.png",z]);
    }
    selectZoom(150);
    assert(factoryState==dump(f)&&!h.dirty&&!h.edits);
    set(f,Waveform,0);set(b.get(),Waveform,0);[view refresh:NO];
    assert(get(f,Seed)==67);preview(view,@"Seed67.png");
    auto d=read(f);
    std::puts("PASS  neutral title, dark and light, seven menu zoom levels, one request per changed size and no automation edits");
    const auto beforeRanges=dump(f);
    set(f,Minimum,65536);set(f,Maximum,0);preview(view,@"RangesReversed.png");
    set(f,Minimum,64750);set(f,Maximum,50932);set(f,Seed,65536);preview(view,@"Ranges.png");
    loadRecord(f,beforeRanges);[view refresh:YES];
    const int otherSeed=get(b.get(),Seed);
    auto seedValue=[&](){return int(plain(Seed,get(f,Seed)/65536.));};
    auto field=[&]()->NSTextField*{
        for(NSView* v in view.subviews)if([v isKindOfClass:NSTextField.class])return (NSTextField*)v;
        return nil;
    };
    auto beginSeed=[&](){
        const int before=h.edits,value=seedValue();
        assert(!field());click(353,67);assert(!field()&&h.edits==before&&seedValue()==value);
        click(353,67,false,2);
        NSText* editor=field().currentEditor;
        assert(editor&&window.firstResponder==editor&&editor.string.intValue==value);
        assert(NSEqualRanges(editor.selectedRange,NSMakeRange(0,editor.string.length)));
        assert(h.edits==before&&seedValue()==value);
    };
    auto type=[&](NSString* s){
        NSTextView* editor=(NSTextView*)field().currentEditor;assert(editor);
        [editor selectAll:nil];[editor insertText:s replacementRange:editor.selectedRange];
    };
    auto command=[&](SEL selector){
        NSTextView* editor=(NSTextView*)field().currentEditor;assert(editor);
        [editor doCommandBySelector:selector];
    };
    auto key=[&](NSString* text,unsigned short code,NSEventModifierFlags flags=0,bool app=false){
        for(bool down:{true,false}){
            NSEvent* event=[NSEvent keyEventWithType:down?NSEventTypeKeyDown:NSEventTypeKeyUp
                location:NSZeroPoint modifierFlags:flags timestamp:NSProcessInfo.processInfo.systemUptime
                windowNumber:window.windowNumber context:nil characters:text charactersIgnoringModifiers:text
                isARepeat:NO keyCode:code];
            if(app)[NSApp sendEvent:event];else [window sendEvent:event];
        }
    };
    auto confirm=[&](NSString* s,int wanted){
        int n=h.edits;
        const bool changed=wanted!=seedValue();
        beginSeed();type(s);assert(h.edits==n);
        command(@selector(insertNewline:));
        assert(!field()&&h.edits==n+int(changed)&&seedValue()==wanted);
    };
    for(int theme=0;theme<2;++theme){
        for(int z:reui::zoomValues)@autoreleasepool{
            selectZoom(z);
            beginSeed();checkSeedBaseline(view,field());
            type(@"0");checkSeedBaseline(view,field());
            type(@"65535");checkSeedBaseline(view,field());
            command(@selector(cancelOperation:));assert(!field()&&seedValue()==67);
        }
        toggleTheme();
    }
    selectZoom(150);
    std::puts("PASS  selected and typed Seed digits stay centered at seven zoom levels in both themes");
    // No hit zone is shared by the Seed label, entry, arrow and Repeat.
    auto toggleRepeat=[&](){click(470,67);};
    assert(!get(f,Repeat)&&!get(b.get(),Repeat));
    int changesBefore=h.edits;
    click(470,67,true);assert(!get(f,Repeat)&&!h.kills);
    send(NSEventTypeLeftMouseDown,470,67);send(NSEventTypeLeftMouseUp,415,67);
    send(NSEventTypeLeftMouseDown,415,67);send(NSEventTypeLeftMouseUp,470,67);
    assert(get(f,Seed)==67&&h.edits==changesBefore&&!get(f,Repeat)&&!field());
    toggleRepeat();assert(get(f,Repeat)==65536&&get(f,Seed)==67&&!get(b.get(),Repeat));
    assert(h.edits==changesBefore+1&&!h.kills);
    preview(view,@"Repeat.png");
    auto originalRepeat=dump(f);set(f,Seed,12345);
    preview(view,@"RandomDark.png");toggleTheme();
    preview(view,@"RandomLight.png",true);toggleTheme();loadRecord(f,originalRepeat);
    auto repeating=dump(f);
    confirm(@"65535",65535);assert(get(f,Repeat)==65536);
    beginSeed();preview(view,@"RepeatEdit.png");command(@selector(cancelOperation:));
    hide();view=show();assert(get(f,Repeat)==65536&&seedValue()==65535);
    click(415,67);assert(seedValue()!=65535&&get(f,Repeat)==65536);
    toggleRepeat();assert(!get(f,Repeat));
    loadRecord(f,repeating);assert(get(f,Repeat)==65536&&seedValue()==67);
    for(auto form:{Wave::Random,Wave::Bin,Wave::Stray,Wave::Glider}){
        set(f,Waveform,int(form)*8192);[view refresh:YES];
        toggleRepeat();assert(!get(f,Repeat));toggleRepeat();assert(get(f,Repeat)==65536);
    }
    for(auto form:{Wave::Sine,Wave::Triangle,Wave::Square,Wave::Up,Wave::Down}){
        set(f,Waveform,int(form)*8192);[view refresh:YES];toggleRepeat();
        assert(get(f,Repeat)==65536&&seedValue()==67&&!field());
    }
    apply(f,d);assert(!get(f,Repeat)&&!h.kills);
    std::puts("PASS  Repeat hit target, arrow and seed isolation, on/off, cancel, restore, unchanged non-random modes");
    int before=h.edits;
    send(NSEventTypeLeftMouseDown,415,67);send(NSEventTypeLeftMouseUp,340,67);
    click(353,67,true,2);assert(!field()&&h.edits==before);
    beginSeed();type(@"50123");preview(view,@"Seed.png");
    command(@selector(cancelOperation:));assert(!field()&&h.edits==before&&seedValue()==67);
    beginSeed();
    for(NSString* invalid in @[@"65536",@"-2",@"",@"1.5",@"4e2",@"2a",@"999999999999999999999"]){
        type(invalid);command(@selector(insertNewline:));
        assert(field().currentEditor&&h.edits==before&&seedValue()==67);
    }
    type(@"0");command(@selector(insertNewline:));assert(!field()&&seedValue()==0);
    confirm(@"00042",42);confirm(@"42",42);confirm(@"３２７６８",32768);confirm(@"65535",65535);
    auto top=read(f);apply(f,d);assert(seedValue()==67);apply(f,top);assert(seedValue()==65535);
    before=h.edits;
    beginSeed();key(@"4",21);key(@"2",19);assert([field().currentEditor.string isEqualToString:@"42"]);
    key(@"\r",36);assert(!field()&&seedValue()==42&&h.edits==before+1);
    beginSeed();key(@"5",23);key(@"\033",53);assert(!field()&&seedValue()==42&&h.edits==before+1);
    beginSeed();type(@"9876");key(@"a",0,NSEventModifierFlagCommand,true);
    assert(field().currentEditor.selectedRange.length==4);
    key(@"\033",53,0,true);assert(!field()&&seedValue()==42&&h.edits==before+1);
    beginSeed();key(@"7",89,NSEventModifierFlagNumericPad);key(@"\003",76,NSEventModifierFlagNumericPad);
    assert(!field()&&seedValue()==7&&h.edits==before+2);
    beginSeed();type(@"111");click(415,67);assert(!field()&&h.edits==before+3&&seedValue()!=7);
    beginSeed();type(@"2468");click(330,120);assert(!field()&&seedValue()==2468);
    beginSeed();type(@"65536");click(330,120);assert(!field()&&seedValue()==2468);
    before=h.edits;
    beginSeed();type(@"75");set(f,Seed,1678);command(@selector(insertNewline:));
    assert(!field()&&seedValue()==1678&&h.edits==before);
    beginSeed();type(@"32");apply(f,d);[view refresh:NO];assert(!field()&&seedValue()==67);
    beginSeed();type(@"122");set(f,Waveform,8192);[view refresh:NO];
    assert(!field()&&seedValue()==67);apply(f,d);
    beginSeed();type(@"876");hide();view=show();assert(!field()&&seedValue()==67&&h.edits==before);
    for(auto w:{Wave::Random,Wave::Bin,Wave::Stray,Wave::Glider}){
        set(f,Waveform,int(w)*8192);confirm(@"12345",12345);
        click(415,67);assert(!field()&&seedValue()!=12345);
    }
    assert(get(b.get(),Seed)==otherSeed&&!h.kills);apply(f,d);
    std::puts("PASS  inline Seed: two clicks, four waves, arrow, bounds, invalid input, Esc, blur, automation, restore, detach, instance isolation");
    press(mac::MapButton);assert(!h.kills&&!h.dirty);
    NSMenu* stale=[view waveMenu];assert(stale.numberOfItems==waveCount);
    apply(f,d);[stale performActionForItemAtIndex:1];assert(get(f,Waveform)==0);
    set(f,Jitter,32768);set(f,Smooth,65536);
    set(f,Sync,65536);set(f,Division,int(std::lround(65536.*9/23.)));
    for(unsigned i=0;i<waveCount;++i){
        NSMenu* menu=[view waveMenu];const NSInteger wi=[menu indexOfItemWithTag:i];assert(wi>=0);
        assert(menu.numberOfItems==waveCount&&[menu itemAtIndex:wi].image);
        assert([[menu itemAtIndex:wi].title isEqualToString:@(waves[i])]);
        assert([[menu itemAtIndex:wi].image TIFFRepresentation].length>100);
        [menu performActionForItemAtIndex:wi];
        assert(get(f,Waveform)==int(i*8192));
        assert([view.waveMenu itemAtIndex:wi].state==NSControlStateValueOn);
        assert(!h.kills&&get(f,Sync)==65536&&get(f,Division)==int(std::lround(65536.*9/23.)));
        if(!i){assert(get(f,Jitter)==32768&&get(f,Smooth)==65536);continue;}
        assert(!get(f,Jitter)&&!get(f,Smooth));
        if(Wave(i)==Wave::Sine){
            preview(view,@"SineDark.png");toggleTheme();
            preview(view,@"SineLight.png",true);toggleTheme();
            set(f,Phase,32768);const int old=h.edits;
            click(460,67);click(460,67,true);click(460,67,false,2);
            assert(get(f,Phase)==32768&&old==h.edits);
            click(452,317,false,2);assert(get(f,Phase)==0);
        }else set(f,Phase,0);
        if(hasSkew(Wave(i))||Wave(i)==Wave::Square){
            auto p=Wave(i)==Wave::Square?PulseWidth:Skew;
            send(NSEventTypeLeftMouseDown,430,67);send(NSEventTypeLeftMouseDragged,430,35);
            send(NSEventTypeLeftMouseUp,430,35);assert(get(f,p)>32768);
            click(430,67,false,2);assert(get(f,p)==32768);
        }
        preview(view,[NSString stringWithFormat:@"%s.png",waves[i]]);
    }
    [view.waveMenu performActionForItemAtIndex:5];
    assert(get(f,Jitter)==32768&&get(f,Smooth)==65536&&!h.kills);
    apply(f,d);
    auto drag=[&](int x,int y,double screenPoints,bool shift=false){
        const double travel=screenPoints*view.bounds.size.height/view.frame.size.height;
        send(NSEventTypeLeftMouseDown,x,y);
        send(NSEventTypeLeftMouseDragged,x,y-travel,1,shift?NSEventModifierFlagShift:0);
        send(NSEventTypeLeftMouseUp,x,y-travel);
    };
    before=h.edits;
    drag(160,247,40);drag(250,247,110);
    assert(h.edits==before&&!get(f,Steps)&&get(f,WaveShape)==32768);
    set(f,Waveform,int(Wave::Sine)*8192);
    drag(160,247,25.4);drag(250,247,100.54);
    assert(get(f,WaveShape)==45875&&int(plain(Steps,get(f,Steps)/65536.))==6);
    send(NSEventTypeLeftMouseDown,160,247);preview(view,@"AdjustShape.png");
    send(NSEventTypeLeftMouseUp,160,247);
    preview(view,@"ShapeSteps.png");
    toggleTheme();
    preview(view,@"ShapeStepsLight.png",true);
    toggleTheme();
    click(160,247,false,2);click(250,247,false,2);
    assert(get(f,WaveShape)==32768&&!get(f,Steps));
    send(NSEventTypeLeftMouseDown,482,349);preview(view,@"Trigger.png");
    send(NSEventTypeLeftMouseUp,482,349);preview(view,@"TriggerUp.png");
    assert(![[NSData dataWithContentsOfFile:@"Trigger.png"] isEqual:[NSData dataWithContentsOfFile:@"TriggerUp.png"]]);
    drag(120,67,63.5);drag(205,67,-25.4);
    assert(get(f,Minimum)==32768&&get(f,Maximum)==52429);
    press(mac::FastButton);drag(71,326,140);assert(get(f,Rate)==65536);
    drag(71,326,-130);assert(!get(f,Rate));apply(f,d);
    std::puts("PASS  Shape and Steps gestures, disabled controls, drag and reset, R feedback, separate Min and Max, abrupt Rate change");
    std::puts("PASS  nine menu items, icons, saved textures, automation, direct Phase, Shape, Pulse Width, stale item ignored");
    press(mac::MapButton,true);press(mac::MapButton,true);press(mac::MapButton);assert(!h.kills);
    press(mac::MapButton,true);send(NSEventTypeLeftMouseDown,54,245);send(NSEventTypeLeftMouseUp,300,213);
    press(mac::MapButton);assert(!h.kills);
    press(mac::MapButton,true);send(NSEventTypeLeftMouseDown,54,245);send(NSEventTypeRightMouseUp,54,245);
    press(mac::MapButton);assert(!h.kills);
    press(mac::MapButton,true);[view cancelOperation:nil];press(mac::MapButton);assert(!h.kills);
    press(mac::MapButton,true);apply(f,d);press(mac::MapButton);assert(!h.kills);
    press(mac::MapButton,true);hide();view=show();press(mac::MapButton);assert(!h.kills);
    press(mac::RunButton);assert(read(f).run&&!read(b.get()).run);
    press(mac::HoldButton);assert(get(f,Hold)==65536);press(mac::HoldButton);
    press(mac::FastButton);assert(get(f,Boost)==65536);press(mac::FastButton);
    auto seed=get(f,Seed);click(415,67);assert(get(f,Seed)!=seed);
    press(mac::PowerButton);assert(get(f,Bypass)==65536);preview(view,@"Bypass.png",false,true);press(mac::PowerButton);assert(!get(f,Bypass));
    [view refresh:YES];
    assert(![view respondsToSelector:NSSelectorFromString(@"timeMenu")]);
    int rate=get(f,Rate);click(76,360);click(76,360,true);click(71,325,true);
    assert(get(f,Rate)==rate);
    drag(72,360,25);assert(get(f,Rate)>rate);
    drag(71,285,-25);assert(get(f,Rate)==rate);
    click(70,360,false,2);assert(std::abs(plain(Rate,get(f,Rate)/65536.)-1.)<.001);
    press(mac::SyncButton);assert(get(f,Sync)==65536);
    click(71,285,false,2);click(71,360,true);
    assert(get(f,Division)==int(std::lround(15./23.*65536.)));
    drag(71,360,-34);assert(get(f,Division)==int(std::lround(9./23.*65536.)));
    drag(71,285,148);assert(get(f,Division)==65536);
    drag(71,325,-140);assert(!get(f,Division));
    press(mac::FastButton);assert(!get(f,Boost));
    press(mac::HzButton);assert(!get(f,Sync));
    for(int z:reui::zoomValues){
        selectZoom(z);
        click(248,325,false,2);
        drag(248,325,-47.);assert(get(f,Depth)==int(std::lround((80./127.)*65536.)));
        click(248,325,false,2);drag(248,325,-63.5);assert(get(f,Depth)==32768);
        click(248,325,false,2);drag(248,325,-63.5,true);assert(get(f,Depth)==62259);
        set(f,Waveform,8192);
        click(160,247,false,2);drag(160,247,33.);
        assert(get(f,WaveShape)==int(std::lround((.5+33./127.)*65536.)));
        click(250,247,false,2);drag(250,247,33.);
        assert(plain(Steps,get(f,Steps)/65536.)==19.);
        click(160,247,false,2);click(250,247,false,2);
        set(f,Waveform,0);
    }
    selectZoom(150);
    std::puts("PASS  Live reference drags of 47 and 33 screen points at seven zoom sizes including Shift");
    set(f,Seed,1480);set(f,Rate,26000);set(f,Jitter,16500);set(f,Smooth,13001);
    for(int i=0;i<3200;i++)f->NewTick();
    assert(h.count>100&&h.routes==1);
    preview(view,@"Running.png");
    for(int i=0;i<500;++i)f->NewTick();
    preview(view,@"RunningLater.png");
    {
        const auto original=dump(f);
        set(f,Waveform,8192);set(f,Boost,0);set(f,Sync,0);set(f,WaveShape,32768);
        set(f,Depth,65536);set(f,Steps,0);set(f,Offset,32768);set(f,Phase,0);
        set(f,Jitter,0);set(f,Smooth,0);set(f,Minimum,0);set(f,Maximum,65536);
        auto sweep=[&](double hz,int ticks,NSString* name){
            set(f,Boost,hz>40.?65536:0);
            set(f,Rate,int(std::lround(65536.*rateN(hz>40.?hz/10.:hz))));
            for(int j=0;j<ticks;++j)f->NewTick();
            preview(view,name);
        };
        sweep(1.,640,@"Sine1.png");
        drag(452,317,62.5);preview(view,@"Phase49.png");click(452,317,false,2);
        click(72,327);preview(view,@"RateFocus.png");click(300,144);sweep(10.,640,@"Sine10.png");
        sweep(17.26,640,@"Sine17.png");sweep(20.,640,@"Sine20.png");
        sweep(1.,192,@"SineTransition.png");sweep(40.,640,@"Sine40.png");
        sweep(400.,640,@"Sine400.png");sweep(1.,192,@"BandTransition.png");
        set(f,Jitter,65536);sweep(400.,640,@"FastJitter.png");
        sweep(.1,192,@"JitterTransition.png");set(f,Jitter,0);sweep(.1,640,@"Recovered.png");
        set(f,Seed,12345);set(f,Waveform,int(Wave::Stray)*8192);
        set(f,Smooth,0);set(f,Jitter,0);
        sweep(1.,640,@"StraySmooth.png");
        set(f,Waveform,int(Wave::Glider)*8192);set(f,Jitter,0);set(f,Smooth,0);
        sweep(1.,192,@"WaveTransition.png");sweep(1.,640,@"GliderSmooth.png");
        loadRecord(f,original);
    }
    std::puts("PASS  static title before and during playback in both themes");
    auto saved=read(f);int edits=h.edits;
    press(mac::MapButton,true);preview(view,@"Clear.png");press(mac::MapButton);
    auto after=read(f);assert(!memcmp(&saved,&after,sizeof saved));
    assert(h.kills==1&&h.killedLast==0&&h.killedTag==20&&h.edits==edits&&h.first==0&&h.second==255);
    press(mac::RunButton);assert(!read(f).run);
    press(mac::MapButton,true);press(mac::MapButton);assert(h.kills==2&&!read(f).run);
    auto old=multi(f);loadExtended(f,old);assert(f->info->controllers==8);
    press(mac::MapButton,true);press(mac::MapButton,true);
    auto restored=saveFull(f);assert(!memcmp(&old,&restored,sizeof old));
    press(mac::MapButton,true);press(mac::MapButton);
    assert(h.kills==3&&h.killedLast==7&&h.changes==1&&f->info->controllers==1&&read(f).run);
    assert(read(b.get()).outputs==1&&!read(b.get()).run);
    // The former resize handle is ordinary empty background, even during Run.
    selectZoom(200);
    const auto beforeCorner=dump(f);
    const int sent=h.resizes,editCount=h.edits,dirty=h.dirty;
    send(NSEventTypeLeftMouseDown,518,374);
    for(int i=0;i<1024;++i)send(NSEventTypeLeftMouseDragged,518+i%160-60.,374-i%100);
    send(NSEventTypeLeftMouseUp,248,325);
    click(518,374,false,2);
    assert(h.resizes==sent&&h.edits==editCount&&h.dirty==dirty&&dump(f)==beforeCorner);
    assert(NSEqualSizes(view.frame.size,NSMakeSize(528,384)));
    click(248,325,false,2);drag(248,325,-63.5);assert(get(f,Depth)==32768);
    std::puts("PASS  1024 corner drag events do not resize, then Depth edits immediately");
    // FL sets the outer NSView frame to its exposed bounds after a resize.
    NSView* root=(__bridge NSView*)f->editor;
    [root setFrameSize:root.bounds.size];
    assert(NSEqualSizes(root.bounds.size,view.frame.size));
    toggleRepeat();assert(get(f,Repeat)==65536);
    confirm(@"65535",65535);beginSeed();preview(view,@"SeedLarge.png");command(@selector(cancelOperation:));
    toggleRepeat();assert(!get(f,Repeat));
    hide();view=show();assert(view.frame.size.width==528);
    selectZoom(200);
    selectZoom(150);
    // A deliberate action must not wait for the restored preview to expire.
    f->Dispatcher(fl::SetPlaying,0,0);
    f->Dispatcher(fl::SetIOLatency,0,2048);
    set(f,Sync,65536);
    int initialCount=h.count;
    f->Dispatcher(fl::ProjectLoaded,0,0);f->NewTick();
    assert(h.count==initialCount);
    press(mac::RunButton);assert(!read(f).run);
    press(mac::RunButton);f->NewTick();
    assert(read(f).run&&h.count==initialCount+1);
    f->Dispatcher(fl::ProjectLoaded,0,0);f->NewTick();
    assert(h.count==initialCount+1);
    drag(248,325,-12.);f->NewTick();
    assert(h.count==initialCount+2);
    set(f,Sync,0);f->Dispatcher(fl::SetIOLatency,0,0);
    std::puts("PASS  manual Run and dial edits cancel the startup preview guard");
    hide();int count=h.count;for(int i=0;i<800;i++)f->NewTick();assert(h.count>count);
    for(int i=0;i<40;++i)@autoreleasepool{view=show();beginSeed();hide();}
    view=show();beginSeed();a.reset();assert(view.superview==nil&&parent.subviews.count==0&&!field());
    [window close];
    std::puts("PASS  AppKit attach, repeated detach, Run/Stop, closed-panel output, seed, bypass, hold, direct Hz/Sync drags without menus, dial edits");
    std::puts("PASS  stale confirmation, cancel, release outside, wrong button, single and eight-way Clear All, independent second instance");
    std::puts("PASS  menu-only zoom, remembered size, reset via 150 percent and preview colors");
}
}
int main(int argc,char** argv){
    @autoreleasepool{
        assert(argc==2);[NSApplication sharedApplication];
        auto* lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
        if(!lib){puts(dlerror());return 1;}
        auto make=reinterpret_cast<Factory>(dlsym(lib,"CreatePlugInstance"));assert(make);
        checkZoomGeometry();checkUI(make);checkFiles(make);assert(!dlclose(lib));
    }
}
