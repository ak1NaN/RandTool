#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#include "Draw.hpp"

using namespace sml;
namespace rt=sml::mac;

// Small template icons inherit the native menu's selection and text colors.
// Built only while opening a menu, never on a tick or for a hidden editor.
static NSImage* waveIcon(Wave w){
    NSImage* icon=[NSImage imageWithSize:NSMakeSize(28,16) flipped:YES drawingHandler:^BOOL(NSRect area){
        (void)area;
        NSBezierPath* path=[NSBezierPath bezierPath];
        path.lineWidth=1.45;path.lineJoinStyle=NSLineJoinStyleRound;
        Config c(Values{});c.wave=w;c.seed=13;c.skew=0.;c.pulse=.5;
        double last=0.;
        for(int i=0;i<=104;i++){
            const double t=double(i)/104.,cy=t*(hasSeed(w)?5.99:1.999);
            const double y=13.-10.*waveformValue(c,int64_t(cy),cy-std::floor(cy));
            NSPoint p=NSMakePoint(1.+26.*t,y);
            if(!i)[path moveToPoint:p];else{
                if(hardEdges(w)&&y!=last)[path lineToPoint:NSMakePoint(p.x,last)];
                [path lineToPoint:p];
            }
            last=y;
        }
        [NSColor.blackColor setStroke];[path stroke];return YES;
    }];
    [icon setTemplate:YES];return icon;
}

// Reject partial parses and values that would wrap or silently clamp. Accept
// full-width digits as well, so typing with a Chinese IME works as expected.
static int seedNumber(NSString* input){
    NSString* s=[input stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if(!s.length||s.length>5)return -1;
    int value=0;
    for(NSUInteger i=0;i<s.length;i++){
        unichar c=[s characterAtIndex:i];
        if(c>=0xff10&&c<=0xff19)c=c-0xff10+'0';
        if(c<'0'||c>'9')return -1;
        value=value*10+c-'0';
    }
    return value<=specs[Seed].n?value:-1;
}

// This is the native Fruity editor. Keep its Objective-C class name separate
// from all versions of the earlier VST3, which may coexist in the same FL.
@interface AK1RANDInternal170View : NSView<NSTextFieldDelegate>
-(instancetype)initWithProcessor:(rt::Runtime*)processor size:(int)size resize:(ResizeLink)link;
-(void)detach;
-(void)resizePanel:(int)w;
-(void)refresh:(BOOL)force;
@end

@implementation AK1RANDInternal170View {
    rt::Panel _input;
    rt::Canvas _canvas;
    ResizeLink _resize;
    NSTimer* _timer;
    int _period;
    NSPoint _gripStart;
    int _gripWidth;
    BOOL _ctrlClick;
    unsigned _menuRevision;
    NSTextField* _seedField;
    id _seedKeys;
    unsigned _seedRevision;
    Wave _seedWave;
    double _seedOrigin;
    Values _lastValues;
    int _lastLevel,_lastLane;
    bool _lastLive,_lastRun,_lastEnabled,_lastConfirmation,_lastRepeatPlaying;
    double _span,_lastMotion,_lastTrace,_lastBpm,_lastBar;
    uint32_t _scopeRevision;
}
-(BOOL)isFlipped{return YES;}
-(BOOL)isOpaque{return YES;}
-(BOOL)acceptsFirstResponder{return YES;}
-(BOOL)acceptsFirstMouse:(NSEvent*)e{(void)e;return YES;}
-(BOOL)mouseDownCanMoveWindow{return NO;}
-(instancetype)initWithProcessor:(rt::Runtime*)processor size:(int)size resize:(ResizeLink)link{
    self=[super initWithFrame:NSMakeRect(0,0,size,zoom::proportional(size))];
    if(!self)return nil;
    _input.bind(processor);_resize=link;
    _lastLevel=-1;_lastLane=-2;_lastTrace=-1;
    self.autoresizesSubviews=NO;self.autoresizingMask=NSViewNotSizable;
    [self setBounds:NSMakeRect(0,0,sml::width,sml::height)];
    self.wantsLayer=YES;
    self.layerContentsRedrawPolicy=NSViewLayerContentsRedrawOnSetNeedsDisplay;
    [self setAccessibilityLabel:@"RAND Tool"];
    [self refresh:YES];
    return self;
}
-(void)resizePanel:(int)w{
    [self setFrameSize:NSMakeSize(w,zoom::proportional(w))];
    [self setBounds:NSMakeRect(0,0,sml::width,sml::height)];
    [self.window invalidateCursorRectsForView:self];
    [self refresh:YES];
}
-(void)resetCursorRects{
    [super resetCursorRects];
    if(_input.runtime&&hasSeed(_input.runtime->knobs.active())){
        [self addCursorRect:rt::rect(rt::seedTitle) cursor:NSCursor.IBeamCursor];
        [self addCursorRect:rt::rect(rt::seedEntry) cursor:NSCursor.IBeamCursor];
        [self addCursorRect:rt::rect(rt::seedArrow) cursor:NSCursor.pointingHandCursor];
        [self addCursorRect:rt::rect(rt::repeatBox) cursor:NSCursor.pointingHandCursor];
    }
    if(_resize.request)[self addCursorRect:NSMakeRect(zoom::cornerX,zoom::cornerY,18,17) cursor:NSCursor.crosshairCursor];
}
// Use the normal parameter edit path exactly once per confirmed change. An
// open edit never takes precedence over a newer preset or host automation.
-(BOOL)seedStillCurrent{
    auto* r=_input.runtime;
    return r&&_seedRevision==r->revision.load()&&_seedWave==r->knobs.active()&&_seedOrigin==r->knobs.get(Seed);
}
-(void)finishSeed:(int)number{
    NSTextField* field=_seedField;
    if(!field)return;
    _seedField=nil;field.delegate=nil;
    if(_seedKeys){[NSEvent removeMonitor:_seedKeys];_seedKeys=nil;}
    [field abortEditing];[field removeFromSuperview];
    if(number>=0&&[self seedStillCurrent]){
        const double value=fromPlain(Seed,number);
        if(value!=_seedOrigin)_input.runtime->edit(Seed,value);
    }
    self.needsDisplay=YES;
}
-(void)beginSeed{
    auto* r=_input.runtime;
    if(!r||!self.window||_seedField||!hasSeed(r->knobs.active()))return;
    _seedRevision=r->revision.load();_seedWave=r->knobs.active();_seedOrigin=r->knobs.get(Seed);
    NSTextField* field=[[NSTextField alloc] initWithFrame:NSMakeRect(19,213,62,21)];
    field.bordered=NO;field.bezeled=NO;field.focusRingType=NSFocusRingTypeNone;
    field.editable=YES;field.selectable=YES;field.usesSingleLineMode=YES;
    field.font=[NSFont monospacedDigitSystemFontOfSize:15 weight:NSFontWeightSemibold];
    field.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    field.drawsBackground=YES;
    field.backgroundColor=[NSColor colorWithSRGBRed:.085 green:.095 blue:.12 alpha:1.];
    field.textColor=[NSColor colorWithSRGBRed:1 green:.76 blue:.29 alpha:1.];
    field.wantsLayer=YES;field.layer.cornerRadius=3;field.layer.borderWidth=1;
    field.layer.borderColor=field.textColor.CGColor;
    field.stringValue=[NSString stringWithFormat:@"%d",int(plain(Seed,_seedOrigin))];
    field.toolTip=@"Seed 0–65535 · Return to apply · Esc to cancel";
    [field setAccessibilityLabel:@"Seed, 0 to 65535"];
    _seedField=field;field.delegate=self;
    [self addSubview:field];
    [field selectText:nil];
    if(!field.currentEditor){[self finishSeed:-1];return;}
    // FL claims Escape and menu shortcuts before the embedded field editor.
    // Keep text editing actions local to this field while it has focus.
    __weak AK1RANDInternal170View* weakSelf=self;
    _seedKeys=[NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^NSEvent*(NSEvent* e){
        AK1RANDInternal170View* panel=weakSelf;
        if(!panel||e.window!=panel.window)return e;
        auto* editor=(NSTextView*)panel->_seedField.currentEditor;
        if(!editor||editor!=e.window.firstResponder||editor.hasMarkedText)return e;
        if(e.keyCode==53){
            [panel finishSeed:-1];[panel.window makeFirstResponder:panel];
            return nil;
        }
        const auto modifiers=e.modifierFlags&(NSEventModifierFlagCommand|NSEventModifierFlagOption|
            NSEventModifierFlagControl|NSEventModifierFlagShift);
        if(modifiers!=NSEventModifierFlagCommand)return e;
        NSString* key=e.charactersIgnoringModifiers.lowercaseString;
        if([key isEqualToString:@"a"])[editor selectAll:nil];
        else if([key isEqualToString:@"c"])[editor copy:nil];
        else if([key isEqualToString:@"x"])[editor cut:nil];
        else if([key isEqualToString:@"v"])[editor pasteAsPlainText:nil];
        else return e;
        return nil;
    }];
    _input.report("Seed 0-65535. Return to apply, Esc to cancel.");
}
-(BOOL)control:(NSControl*)control textView:(NSTextView*)editor doCommandBySelector:(SEL)command{
    if(control!=_seedField)return NO;
    const BOOL cancel=command==@selector(cancelOperation:);
    if(!cancel&&command!=@selector(insertNewline:)&&command!=@selector(insertNewlineIgnoringFieldEditor:)&&
       command!=@selector(insertTab:)&&command!=@selector(insertBacktab:))return NO;
    const int number=cancel?-1:seedNumber(editor.string);
    if(!cancel&&number<0){
        _seedField.layer.borderColor=NSColor.systemRedColor.CGColor;
        [editor selectAll:nil];_input.report("Use a whole number from 0 to 65535.");return YES;
    }
    [self finishSeed:number];[self.window makeFirstResponder:self];
    return YES;
}
-(void)controlTextDidChange:(NSNotification*)notification{
    if(notification.object==_seedField)
        _seedField.layer.borderColor=_seedField.textColor.CGColor;
}
-(void)controlTextDidEndEditing:(NSNotification*)notification{
    if(notification.object!=_seedField)return;
    const BOOL cancel=[notification.userInfo[@"NSTextMovement"] integerValue]==NSCancelTextMovement;
    [self finishSeed:cancel?-1:seedNumber(_seedField.stringValue)];
}
-(void)cadence:(int)ms{
    if(_period==ms)return;
    [_timer invalidate];_timer=nil;_period=ms;
    if(!ms)return;
    __weak AK1RANDInternal170View* weakSelf=self;
    _timer=[NSTimer timerWithTimeInterval:ms*.001 repeats:YES block:^(NSTimer* t){
        AK1RANDInternal170View* view=weakSelf;
        if(view)[view onTick];else [t invalidate];
    }];
    _timer.tolerance=ms>=60?.012:.001;
    [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
}
-(void)viewWillMoveToWindow:(NSWindow*)window{
    [self finishSeed:-1];
    [NSNotificationCenter.defaultCenter removeObserver:self];
    [self cadence:0];_input.cancel();_gripWidth=0;
    [super viewWillMoveToWindow:window];
}
-(void)viewDidMoveToWindow{
    [super viewDidMoveToWindow];
    if(!_input.runtime||!self.window)return;
    NSNotificationCenter* nc=NSNotificationCenter.defaultCenter;
    for(NSString* key in @[NSWindowDidResignKeyNotification,NSWindowWillCloseNotification,
                          NSWindowDidMiniaturizeNotification]){
        [nc addObserver:self selector:@selector(lostFocus:) name:key object:self.window];
    }
    [nc addObserver:self selector:@selector(visibilityChanged:) name:NSWindowDidChangeOcclusionStateNotification object:self.window];
    [self refresh:YES];
}
-(void)lostFocus:(NSNotification*)notification{
    if(notification)[self finishSeed:-1];
    _gripWidth=0;_ctrlClick=NO;_input.cancel();[self refresh:NO];
}
-(void)visibilityChanged:(NSNotification*)notification{
    (void)notification;
    if([self visible])[self refresh:YES];
    else{[self lostFocus:nil];[self cadence:0];}
}
-(void)viewDidHide{[self finishSeed:-1];[super viewDidHide];[self lostFocus:nil];[self cadence:0];}
-(void)viewDidUnhide{[super viewDidUnhide];[self refresh:YES];}
-(void)viewDidChangeBackingProperties{
    [super viewDidChangeBackingProperties];[self refresh:YES];
}
-(BOOL)visible{
    NSWindow* w=self.window;
    return w&&w.isVisible&&!w.isMiniaturized&&!self.hiddenOrHasHiddenAncestor&&
        (w.occlusionState&NSWindowOcclusionStateVisible);
}
-(void)onTick{
    if(!_input.runtime||!self.window){[self cadence:0];return;}
    if(![self visible]){[self cadence:120];return;}
    [self refresh:NO];
}
-(void)detach{
    [self finishSeed:-1];
    [self cadence:0];[NSNotificationCenter.defaultCenter removeObserver:self];
    _input.bind(nullptr);_resize={};_gripWidth=0;
    [self removeFromSuperview];
}
-(void)dealloc{
    if(_seedKeys)[NSEvent removeMonitor:_seedKeys];
    [_timer invalidate];[NSNotificationCenter.defaultCenter removeObserver:self];
}
-(void)refresh:(BOOL)force{
    auto* r=_input.runtime;if(!r)return;
    if(_input.checkRevision()){_gripWidth=0;force=YES;}
    if(_seedField&&![self seedStillCurrent])[self finishSeed:-1];
    const bool live=rt::tracing(*r),run=r->requested.load(),enabled=r->enabled.load();
    const int lane=r->lane.load(),level=live?r->displayValue.load():-1;
    const Values v=r->knobs.snapshot();
    if(v[Waveform]!=_lastValues[Waveform])[self.window invalidateCursorRectsForView:self];
    const bool repeatPlaying=v[Repeat]>.5&&v[Sync]<.5&&hasSeed(waveAt(v[Waveform]))&&r->playing.load();
    const double bpm=r->lastBpm.load(),bar=r->lastBar.load();
    const bool full=force||repeatPlaying!=_lastRepeatPlaying||v!=_lastValues||bpm!=_lastBpm||bar!=_lastBar||
        live!=_lastLive||run!=_lastRun||enabled!=_lastEnabled||lane!=_lastLane;
    const double now=CACurrentMediaTime(),at=r->clock.now();
    uint32_t changes=r->scope.changes.load();
    if(changes!=_scopeRevision||live!=_lastLive)_lastMotion=now;
    if(full){const Config c(v);_span=Scope::span(c.hz(bpm,bar),c.wave);}
    const bool moving=live&&(changes!=_scopeRevision||now-_lastMotion<=_span+.05);
    const bool trace=moving&&(changes!=_scopeRevision||at!=_lastTrace);
    const bool number=level!=_lastLevel;
    if(self.window){
        int pixels=int(std::lround(self.frame.size.width*self.window.backingScaleFactor));
        [self cadence:rt::paintInterval(moving||_input.drag>=0,[self visible],pixels)];
    }
    if(full)self.needsDisplay=YES;
    else{
        if(_input.pendingClear!=_lastConfirmation)[self setNeedsDisplayInRect:rt::mapBounds];
        if(trace)[self setNeedsDisplayInRect:rt::waveBounds];
        if(number)[self setNeedsDisplayInRect:rt::readoutBounds];
    }
    if(full||trace)_lastTrace=at;
    if(full||number)_lastLevel=level;
    _lastLane=lane;_lastValues=v;_lastLive=live;_lastRun=run;_lastEnabled=enabled;
    _lastRepeatPlaying=repeatPlaying;
    _lastConfirmation=_input.pendingClear;_lastBpm=bpm;_lastBar=bar;_scopeRevision=changes;
}
-(void)drawRect:(NSRect)dirty{
    auto* r=_input.runtime;if(!r)return;
    auto context=NSGraphicsContext.currentContext.CGContext;if(!context)return;
    _canvas.g=context;CGContextSaveGState(context);
    const auto values=r->knobs.snapshot();
    const Config c(values,r->evolving.load());
    // AppKit can coalesce the graph and text into one large dirtyRect.
    // Inspect its pieces so updating them together needn't repaint the knobs.
    const NSRect* rects=nullptr;NSInteger count=0;
    [self getRectsBeingDrawn:&rects count:&count];
    if(!rects||count<=0){rects=&dirty;count=1;}
    bool wave=false,number=false,button=false,full=false;
    for(NSInteger i=0;i<count;i++){
        const auto part=rects[i];
        if(NSContainsRect(NSInsetRect(rt::waveBounds,-.01,-.01),part))wave=true;
        else if(NSContainsRect(NSInsetRect(rt::readoutBounds,-.01,-.01),part))number=true;
        else if(NSContainsRect(NSInsetRect(rt::mapBounds,-.01,-.01),part))button=true;
        else{full=true;break;}
    }
    if(full)_canvas.full(*r,values,c,_input.pendingClear);
    else{
        const int level=rt::tracing(*r)?r->displayValue.load():-1;
        if(wave)_canvas.waveform(*r,c,level);
        if(number)_canvas.value(level);
        if(button)_canvas.mapState(_input.pendingClear,c.wave);
    }
    CGContextRestoreGState(context);_canvas.g=nullptr;
}
-(void)selectMode:(NSMenuItem*)item{
    auto* r=_input.runtime;
    if(!r||!item.representedObject||[item.representedObject unsignedIntValue]!=r->revision.load())return;
    const NSInteger tag=item.tag;
    _input.cancel();
    if(tag>=0&&tag<NSInteger(waveCount)){
        const auto w=Wave(tag);
        if(w!=r->knobs.active())r->edit(Waveform,fromPlain(Waveform,double(tag)));
    }else if(tag>=100&&tag<104&&r->knobs.active()==Wave::Sine){
        r->edit(Phase,.25*(tag-100));
    }else return;
    [self refresh:YES];
}
-(NSMenu*)waveMenu{
    auto* r=_input.runtime;if(!r)return nil;
    const auto active=r->knobs.active();
    const auto revision=r->revision.load();
    NSMenu* m=[[NSMenu alloc]initWithTitle:@"Waveform"];
    for(unsigned i=0;i<waveCount;++i){
        NSMenuItem* item=[[NSMenuItem alloc]initWithTitle:@(waves[i]) action:@selector(selectMode:) keyEquivalent:@""];
        item.target=self;item.tag=i;item.image=waveIcon(Wave(i));item.representedObject=@(revision);
        if(Wave(i)==active)item.state=NSControlStateValueOn;
        [m addItem:item];
    }
    return m;
}
-(NSMenu*)alignmentMenu{
    auto* r=_input.runtime;if(!r||r->knobs.active()!=Wave::Sine)return nil;
    const auto revision=r->revision.load();
    int current=rt::phaseChoice(r->knobs.get(Phase));
    NSMenu* m=[[NSMenu alloc]initWithTitle:@"Alignment"];
    for(int i=0;i<4;++i){
        NSString* text=[NSString stringWithFormat:@"%s   %d°",rt::phases[i],90*i];
        NSMenuItem* item=[[NSMenuItem alloc]initWithTitle:text action:@selector(selectMode:) keyEquivalent:@""];
        item.target=self;item.tag=i+100;item.representedObject=@(revision);
        if(i==current)item.state=NSControlStateValueOn;
        [m addItem:item];
    }
    return m;
}
-(void)chooseRate:(NSMenuItem*)item{
    auto* r=_input.runtime;
    if(!r||_menuRevision!=r->revision.load())return;
    Id p=Id(item.tag);
    if(p!=Division&&p!=Rate)return;
    r->edit(p,[item.representedObject doubleValue]);[self refresh:NO];
}
-(NSMenu*)timeMenu{
    auto* r=_input.runtime;if(!r)return nil;
    _menuRevision=r->revision.load();
    Config c(r->knobs.snapshot());Id id=c.sync?Division:Rate;
    auto* menu=[[NSMenu alloc] initWithTitle:@"Rate"];
    const int count=c.sync?divCount:display::rateCount;
    for(int i=0;i<count;i++){
        const double level=c.sync?fromPlain(Division,i):rateN(display::rates[i]);
        if(c.sync&&i==15)[menu addItem:NSMenuItem.separatorItem];
        auto text=c.sync?@(divisions[i].label):rt::rateLabel(display::rates[i]*(c.fast?10.:1.));
        auto* item=[[NSMenuItem alloc]initWithTitle:text action:@selector(chooseRate:) keyEquivalent:@""];
        item.target=self;item.tag=id;item.representedObject=@(level);
        if(std::abs(r->knobs.get(id)-level)<1./65536.)item.state=NSControlStateValueOn;
        [menu addItem:item];
    }
    return menu;
}
-(void)startMouse:(NSEvent*)event right:(BOOL)right{
    if(!_input.runtime)return;
    NSPoint p=[self convertPoint:event.locationInWindow fromView:nil];
    // A direct randomize while typing replaces the draft in a single edit.
    if(_seedField&&!right&&rt::seedArrow.contains(int(p.x),int(p.y)))[self finishSeed:-1];
    [self.window makeFirstResponder:self];
    _gripWidth=0;
    if(!right&&zoom::corner(p.x,p.y)&&_resize.request){
        _input.cancel();[self refresh:NO];
        if(event.clickCount>=2){_resize.reset();return;}
        _gripWidth=int(std::lround(self.frame.size.width));
        _gripStart=[event.window convertPointToScreen:event.locationInWindow];return;
    }
    const bool menu=_input.down(int(std::floor(p.x)),int(std::floor(p.y)),event.clickCount>=2,right);
    [self refresh:NO];
    if(menu)[[self timeMenu] popUpMenuPositioningItem:nil atLocation:NSMakePoint(16,p.y+(right?0:5)) inView:self];
}
-(void)mouseDown:(NSEvent*)event{
    _ctrlClick=(event.modifierFlags&NSEventModifierFlagControl)!=0;
    [self startMouse:event right:_ctrlClick];
}
-(void)rightMouseDown:(NSEvent*)event{
    _ctrlClick=NO;[self startMouse:event right:YES];
}
-(void)mouseDragged:(NSEvent*)event{
    if(!_input.runtime||_ctrlClick)return;
    if(_gripWidth){
        NSPoint p=[event.window convertPointToScreen:event.locationInWindow];
        _resize.send(zoom::drag(_gripWidth,p.x-_gripStart.x,_gripStart.y-p.y));return;
    }
    NSPoint p=[self convertPoint:event.locationInWindow fromView:nil];
    _input.move(int(std::floor(p.y)),(event.modifierFlags&NSEventModifierFlagShift)!=0);
    [self refresh:NO];
}
-(void)finishMouse:(NSEvent*)event right:(BOOL)right{
    NSPoint p=[self convertPoint:event.locationInWindow fromView:nil];
    _gripWidth=0;_ctrlClick=NO;
    const auto menu=_input.up(int(std::floor(p.x)),int(std::floor(p.y)),right);
    [self refresh:NO];
    if(menu==rt::Menu::SeedInput){[self beginSeed];return;}
    if(menu!=rt::Menu::None&&self.window.isVisible){
        const bool wave=menu==rt::Menu::Waveform;
        NSMenu* list=wave?[self waveMenu]:[self alignmentMenu];
        [list popUpMenuPositioningItem:nil atLocation:NSMakePoint(16,wave?73:236) inView:self];
    }
}
-(void)mouseUp:(NSEvent*)event{[self finishMouse:event right:_ctrlClick];}
-(void)rightMouseUp:(NSEvent*)event{[self finishMouse:event right:YES];}
-(void)scrollWheel:(NSEvent*)event{
    if(event.momentumPhase!=NSEventPhaseNone)return;
    NSPoint p=[self convertPoint:event.locationInWindow fromView:nil];
    _input.wheel(int(std::floor(p.x)),int(std::floor(p.y)),event.scrollingDeltaY,
                 (event.modifierFlags&NSEventModifierFlagShift)!=0);
    [self refresh:NO];
}
-(void)keyDown:(NSEvent*)e{
    if(e.keyCode==53&&_input.pendingClear){_input.cancel();[self refresh:NO];}
    else [super keyDown:e];
}
-(void)cancelOperation:(id)sender{
    if(_input.pendingClear){_input.cancel();[self refresh:NO];}
    else [super cancelOperation:sender];
}
-(BOOL)resignFirstResponder{
    [self lostFocus:nil];return [super resignFirstResponder];
}
@end

namespace sml::mac {
struct Editor final:Runtime {
    using Runtime::Runtime;
    // FL measures editor.bounds in points, then sets editor.frame to that
    // size. Keep the host view unscaled. Only the inner drawing view uses
    // the fixed 480 x 350 hit-test / paint coordinate system.
    NSView* hostView=nil;
    AK1RANDInternal170View* panel=nil;
    int logicalWidth=zoom::normal;
    ~Editor()override{display(nullptr);}
    static void resize(void* ptr,int w)noexcept{
        auto& e=*static_cast<Editor*>(ptr);
        if(!e.panel||!e.editor)return;
        const int next=w?zoom::limit(w):zoom::normal;
        if(next==e.logicalWidth)return;
        e.logicalWidth=next;
        [e.hostView setFrameSize:NSMakeSize(next,zoom::proportional(next))];
        [e.panel resizePanel:next];
        e.notify(fl::Resized);
    }
    void display(fl::Window parent)override{
        @autoreleasepool{
            if(panel||hostView){
                editor=nullptr;[panel detach];[hostView removeFromSuperview];
                panel=nil;hostView=nil;
            }
            if(!parent||!NSThread.isMainThread)return;
            NSView* nsParent=(__bridge NSView*)parent;
            if(![nsParent isKindOfClass:NSView.class])return;
            panel=[[AK1RANDInternal170View alloc]initWithProcessor:this size:logicalWidth resize:ResizeLink{this,resize}];
            if(!panel)return;
            hostView=[[NSView alloc] initWithFrame:panel.frame];
            if(!hostView){[panel detach];panel=nil;return;}
            hostView.autoresizesSubviews=NO;
            hostView.autoresizingMask=NSViewNotSizable;
            [hostView addSubview:panel];
            editor=(__bridge void*)hostView;
            [nsParent addSubview:hostView];
            notify(fl::Resized);
        }
    }
};
}
extern "C" __attribute__((visibility("default"))) fl::Effect* CreatePlugInstance(fl::Host* host,fl::Word tag) noexcept{
    try{return host?new sml::mac::Editor(host,tag):nullptr;}catch(...){return nullptr;}
}
