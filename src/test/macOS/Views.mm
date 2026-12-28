#import <AppKit/AppKit.h>
#define RAND_APPKIT_CHECKS 1
#include "Checks.cpp"
#include "../../macOS/Panel.hpp"

@interface NSView (CheckRANDToolView)
-(NSMenu*)timeMenu;
-(NSMenu*)waveMenu;
-(NSMenu*)alignmentMenu;
-(void)refresh:(BOOL)force;
@end
namespace {
void preview(NSView* v,NSString* path){
    [v refresh:YES];
    NSBitmapImageRep* rep=[v bitmapImageRepForCachingDisplayInRect:v.bounds];assert(rep);
    [v cacheDisplayInRect:v.bounds toBitmapImageRep:rep];
    auto png=[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    assert(png.length>3000&&[png writeToFile:path atomically:YES]);
    auto check=[&](double x,double y,int color){
        NSUInteger pixel[5]={};
        [rep getPixel:pixel atX:NSInteger(rep.pixelsWide*x/480.) y:NSInteger(rep.pixelsHigh*y/350.)];
        assert(rep.bitsPerSample==8&&rep.samplesPerPixel>=3);
        const int offset=(rep.bitmapFormat&NSBitmapFormatAlphaFirst)?1:0;
        for(int i=0;i<3;++i)assert(std::abs(int(pixel[i+offset])-((color>>((2-i)*8))&255))<3);
    };
    check(290,13,0xb7bac1);check(145,78,0x20232b);check(354,341,0xa8abb2);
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
    auto send=[&](NSEventType t,int x,int y,int clicks=1,NSEventModifierFlags flags=0){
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
    assert(view.frame.size.width==480&&view.frame.size.height==350);
    preview(view,@"Panel.png");
    auto d=read(f);click(142,16);auto e=read(f);assert(!memcmp(&d,&e,sizeof d)&&!h.dirty);
    const int otherSeed=get(b.get(),Seed);
    auto seedValue=[&](){return int(plain(Seed,get(f,Seed)/65536.));};
    auto field=[&]()->NSTextField*{
        for(NSView* v in view.subviews)if([v isKindOfClass:NSTextField.class])return (NSTextField*)v;
        return nil;
    };
    auto beginSeed=[&](){
        const int before=h.edits,value=seedValue();
        assert(!field());click(36,222);assert(!field()&&h.edits==before&&seedValue()==value);
        click(36,222,false,2);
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
    // No hit zone is shared by the Seed label, entry, arrow and Repeat.
    auto toggleRepeat=[&](){click(100,198);};
    assert(!get(f,Repeat)&&!get(b.get(),Repeat));
    int changesBefore=h.edits;
    click(100,198,true);assert(!get(f,Repeat)&&!h.kills);
    send(NSEventTypeLeftMouseDown,100,198);send(NSEventTypeLeftMouseUp,100,222);
    send(NSEventTypeLeftMouseDown,100,222);send(NSEventTypeLeftMouseUp,100,198);
    assert(get(f,Seed)==13&&h.edits==changesBefore&&!get(f,Repeat)&&!field());
    toggleRepeat();assert(get(f,Repeat)==65536&&get(f,Seed)==13&&!get(b.get(),Repeat));
    assert(h.edits==changesBefore+1&&!h.kills);
    preview(view,@"Repeat.png");
    auto repeating=dump(f);
    confirm(@"65535",65535);assert(get(f,Repeat)==65536);
    beginSeed();preview(view,@"RepeatEdit.png");command(@selector(cancelOperation:));
    hide();view=show();assert(get(f,Repeat)==65536&&seedValue()==65535);
    click(100,222);assert(seedValue()!=65535&&get(f,Repeat)==65536);
    toggleRepeat();assert(!get(f,Repeat));
    loadRecord(f,repeating);assert(get(f,Repeat)==65536&&seedValue()==13);
    for(auto form:{Wave::Random,Wave::Bin,Wave::Stray,Wave::Glider}){
        set(f,Waveform,int(form)*8192);[view refresh:YES];
        toggleRepeat();assert(!get(f,Repeat));toggleRepeat();assert(get(f,Repeat)==65536);
    }
    for(auto form:{Wave::Sine,Wave::Triangle,Wave::Square,Wave::Up,Wave::Down}){
        set(f,Waveform,int(form)*8192);[view refresh:YES];toggleRepeat();
        assert(get(f,Repeat)==65536&&seedValue()==13&&!field());
    }
    apply(f,d);assert(!get(f,Repeat)&&!h.kills);
    std::puts("PASS  Repeat hit target, arrow and seed isolation, on/off, cancel, restore, unchanged non-random modes");
    int before=h.edits;
    send(NSEventTypeLeftMouseDown,100,222);send(NSEventTypeLeftMouseUp,29,222);
    click(36,222,true,2);assert(!field()&&h.edits==before);
    beginSeed();type(@"50123");preview(view,@"Seed.png");
    command(@selector(cancelOperation:));assert(!field()&&h.edits==before&&seedValue()==13);
    beginSeed();
    for(NSString* invalid in @[@"65536",@"-2",@"",@"1.5",@"4e2",@"2a",@"999999999999999999999"]){
        type(invalid);command(@selector(insertNewline:));
        assert(field().currentEditor&&h.edits==before&&seedValue()==13);
    }
    type(@"0");command(@selector(insertNewline:));assert(!field()&&seedValue()==0);
    confirm(@"00042",42);confirm(@"42",42);confirm(@"３２７６８",32768);confirm(@"65535",65535);
    auto top=read(f);apply(f,d);assert(seedValue()==13);apply(f,top);assert(seedValue()==65535);
    before=h.edits;
    beginSeed();key(@"4",21);key(@"2",19);assert([field().currentEditor.string isEqualToString:@"42"]);
    key(@"\r",36);assert(!field()&&seedValue()==42&&h.edits==before+1);
    beginSeed();key(@"5",23);key(@"\033",53);assert(!field()&&seedValue()==42&&h.edits==before+1);
    beginSeed();type(@"9876");key(@"a",0,NSEventModifierFlagCommand,true);
    assert(field().currentEditor.selectedRange.length==4);
    key(@"\033",53,0,true);assert(!field()&&seedValue()==42&&h.edits==before+1);
    beginSeed();key(@"7",89,NSEventModifierFlagNumericPad);key(@"\003",76,NSEventModifierFlagNumericPad);
    assert(!field()&&seedValue()==7&&h.edits==before+2);
    beginSeed();type(@"111");click(100,222);assert(!field()&&h.edits==before+3&&seedValue()!=7);
    beginSeed();type(@"2468");click(330,120);assert(!field()&&seedValue()==2468);
    beginSeed();type(@"65536");click(330,120);assert(!field()&&seedValue()==2468);
    before=h.edits;
    beginSeed();type(@"75");set(f,Seed,1678);command(@selector(insertNewline:));
    assert(!field()&&seedValue()==1678&&h.edits==before);
    beginSeed();type(@"32");apply(f,d);[view refresh:NO];assert(!field()&&seedValue()==13);
    beginSeed();type(@"122");set(f,Waveform,8192);[view refresh:NO];
    assert(!field()&&seedValue()==13);apply(f,d);
    beginSeed();type(@"876");hide();view=show();assert(!field()&&seedValue()==13&&h.edits==before);
    for(auto w:{Wave::Random,Wave::Bin,Wave::Stray,Wave::Glider}){
        set(f,Waveform,int(w)*8192);confirm(@"12345",12345);
        click(100,222);assert(!field()&&seedValue()!=12345);
    }
    assert(get(b.get(),Seed)==otherSeed&&!h.kills);apply(f,d);
    std::puts("PASS  inline Seed: two clicks, four waves, arrow, bounds, invalid input, Esc, blur, automation, restore, detach, instance isolation");
    press(mac::MapButton);assert(!h.kills&&!h.dirty);
    NSMenu* stale=[view waveMenu];assert(stale.numberOfItems==waveCount);
    apply(f,d);[stale performActionForItemAtIndex:1];assert(get(f,Waveform)==0);
    set(f,Jitter,32768);set(f,Smooth,65536);
    set(f,Sync,65536);set(f,Division,int(std::lround(65536.*9/23.)));
    for(unsigned i=0;i<waveCount;++i){
        NSMenu* menu=[view waveMenu];
        assert(menu.numberOfItems==waveCount&&[menu itemAtIndex:i].image);
        assert([[menu itemAtIndex:i].title isEqualToString:@(waves[i])]);
        assert([[menu itemAtIndex:i].image TIFFRepresentation].length>100);
        [menu performActionForItemAtIndex:i];
        assert(get(f,Waveform)==int(i*8192));
        assert([view.waveMenu itemAtIndex:i].state==NSControlStateValueOn);
        assert(!h.kills&&get(f,Sync)==65536&&get(f,Division)==int(std::lround(65536.*9/23.)));
        if(!i){assert(get(f,Jitter)==32768&&get(f,Smooth)==65536);continue;}
        assert(!get(f,Jitter)&&!get(f,Smooth));
        if(Wave(i)==Wave::Sine){
            for(int j=0;j<4;++j){
                NSMenu* align=[view alignmentMenu];assert(align.numberOfItems==4);
                [align performActionForItemAtIndex:j];assert(get(f,Phase)==16384*j);
                assert([[view alignmentMenu] itemAtIndex:j].state==NSControlStateValueOn);
            }
            [view.alignmentMenu performActionForItemAtIndex:1];
        }else{
            assert(!view.alignmentMenu);set(f,Phase,0);
        }
        if(hasSkew(Wave(i))||Wave(i)==Wave::Square){
            auto p=Wave(i)==Wave::Square?PulseWidth:Skew;
            send(NSEventTypeLeftMouseDown,56,220);send(NSEventTypeLeftMouseDragged,56,188);
            send(NSEventTypeLeftMouseUp,56,188);assert(get(f,p)>32768);
            click(56,220,false,2);assert(get(f,p)==32768);
        }
        preview(view,[NSString stringWithFormat:@"%s.png",waves[i]]);
    }
    [view.waveMenu performActionForItemAtIndex:0];
    assert(get(f,Jitter)==32768&&get(f,Smooth)==65536&&!h.kills);
    apply(f,d);
    std::puts("PASS  nine menu items, icons, saved textures, automation, phase presets, Shape, Pulse Width, stale item ignored");
    press(mac::MapButton,true);press(mac::MapButton,true);press(mac::MapButton);assert(!h.kills);
    press(mac::MapButton,true);send(NSEventTypeLeftMouseDown,54,58);send(NSEventTypeLeftMouseUp,300,213);
    press(mac::MapButton);assert(!h.kills);
    press(mac::MapButton,true);send(NSEventTypeLeftMouseDown,54,58);send(NSEventTypeRightMouseUp,54,58);
    press(mac::MapButton);assert(!h.kills);
    press(mac::MapButton,true);[view cancelOperation:nil];press(mac::MapButton);assert(!h.kills);
    press(mac::MapButton,true);apply(f,d);press(mac::MapButton);assert(!h.kills);
    press(mac::MapButton,true);hide();view=show();press(mac::MapButton);assert(!h.kills);
    press(mac::RunButton);assert(read(f).run&&!read(b.get()).run);
    press(mac::HoldButton);assert(get(f,Hold)==65536);press(mac::HoldButton);
    press(mac::FastButton);assert(get(f,Boost)==65536);press(mac::FastButton);
    auto seed=get(f,Seed);click(100,222);assert(get(f,Seed)!=seed);
    press(mac::PowerButton);assert(get(f,Bypass)==65536);press(mac::PowerButton);assert(!get(f,Bypass));
    [view refresh:YES];
    assert(view.timeMenu.numberOfItems==display::rateCount);
    press(mac::SyncButton);assert(get(f,Sync)==65536);
    auto* menu=view.timeMenu;assert(menu.numberOfItems==divCount+1);
    [menu performActionForItemAtIndex:9];assert(get(f,Division)==int(std::lround(9./23.*65536.)));
    press(mac::FastButton);assert(!get(f,Boost));
    press(mac::HzButton);assert(!get(f,Sync));
    send(NSEventTypeLeftMouseDown,217,296);send(NSEventTypeLeftMouseDragged,217,361);
    send(NSEventTypeLeftMouseUp,217,361);assert(get(f,Depth)==32768);
    click(217,296,false,2);assert(get(f,Depth)==65536);
    send(NSEventTypeLeftMouseDown,217,296);
    send(NSEventTypeLeftMouseDragged,217,361,1,NSEventModifierFlagShift);
    send(NSEventTypeLeftMouseUp,217,361);assert(get(f,Depth)==62259);
    set(f,Seed,1480);set(f,Rate,26000);set(f,Jitter,16500);set(f,Smooth,13001);
    for(int i=0;i<3200;i++)f->NewTick();
    assert(h.count>100&&h.routes==1);
    preview(view,@"Running.png");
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
    send(NSEventTypeLeftMouseDown,474,344);send(NSEventTypeLeftMouseDragged,594,344);
    send(NSEventTypeLeftMouseUp,474,344);
    assert(view.frame.size.width==600&&view.frame.size.height==438&&h.resizes>=3);
    // FL uses the exposed NSView bounds to compute the outer window size.
    NSView* root=(__bridge NSView*)f->editor;
    [root setFrameSize:root.bounds.size];
    assert(NSEqualSizes(root.bounds.size,NSMakeSize(600,438)));
    assert(std::abs(view.bounds.size.width-480.)<1e-8&&std::abs(view.bounds.size.height-350.)<1e-8);
    assert(NSEqualSizes(root.bounds.size,view.frame.size));
    toggleRepeat();assert(get(f,Repeat)==65536);
    confirm(@"65535",65535);beginSeed();preview(view,@"SeedLarge.png");command(@selector(cancelOperation:));
    toggleRepeat();assert(!get(f,Repeat));
    hide();view=show();assert(view.frame.size.width==600);
    click(474,344,false,2);assert(view.frame.size.width==480&&view.frame.size.height==350);
    hide();int count=h.count;for(int i=0;i<800;i++)f->NewTick();assert(h.count>count);
    for(int i=0;i<40;++i)@autoreleasepool{view=show();beginSeed();hide();}
    view=show();beginSeed();a.reset();assert(view.superview==nil&&parent.subviews.count==0&&!field());
    [window close];
    std::puts("PASS  AppKit attach, repeated detach, Run/Stop, closed-panel output, seed, bypass, hold, rate menu and dial edits");
    std::puts("PASS  stale confirmation, cancel, release outside, wrong button, single and eight-way Clear All, independent second instance");
    std::puts("PASS  actual host resize notification, remembered size, double-click reset, preview colors");
}
}
int main(int argc,char** argv){
    @autoreleasepool{
        assert(argc==2);[NSApplication sharedApplication];
        auto* lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
        if(!lib){puts(dlerror());return 1;}
        auto make=reinterpret_cast<Factory>(dlsym(lib,"CreatePlugInstance"));assert(make);
        checkUI(make);assert(!dlclose(lib));
    }
}
