#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "Draw.hpp"
#include "Presets.hpp"

enum FileAction:NSInteger {LoadSkin=1001,LoadPreset,SavePreset,ShowFolder,ChooseFolder,DefaultFolder};

using namespace sml;
namespace rt=sml::mac;

static NSSize panelSize(int percent){
    return NSMakeSize(reui::pointsAt(sml::width,percent),reui::pointsAt(sml::height,percent));
}

// Small template icons inherit the native menu's selection and text colors.
// Built only while opening a menu, never on a tick or for a hidden editor.
static NSImage* waveIcon(Wave w){
    NSImage* icon=[NSImage imageWithSize:NSMakeSize(28,16) flipped:YES drawingHandler:^BOOL(NSRect area){
        (void)area;
        NSBezierPath* path=[NSBezierPath bezierPath];
        path.lineWidth=1.45;path.lineJoinStyle=NSLineJoinStyleRound;
        Config c(Values{});c.wave=w;c.seed=sml::defaultSeed;c.skew=0.;c.pulse=.5;
        double last=0.;
        for(int i=0;i<=104;i++){
            const double t=double(i)/104.,cy=t*(hasSeed(w)&&w!=Wave::Stray?5.99:1.999);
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

// Keep the native field editor and its selection inside the outline. The
// two inset values are in the same canvas coordinates as the resting label.
@interface AK1RERAND181SeedCell : NSTextFieldCell
@end
@implementation AK1RERAND181SeedCell
-(void)selectWithFrame:(NSRect)r inView:(NSView*)v editor:(NSText*)e delegate:(id)d
                  start:(NSInteger)i length:(NSInteger)n{
    [super selectWithFrame:NSInsetRect(r,2.,2.) inView:v editor:e delegate:d start:i length:n];
}
-(void)editWithFrame:(NSRect)r inView:(NSView*)v editor:(NSText*)e delegate:(id)d event:(NSEvent*)event{
    [super editWithFrame:NSInsetRect(r,2.,2.) inView:v editor:e delegate:d event:event];
}
@end

// This is the native Fruity editor. Keep its Objective-C class name separate
// from all versions of the earlier VST3, which may coexist in the same FL.
@interface AK1RERANDInternal181View : NSView<NSTextFieldDelegate>
-(instancetype)initWithProcessor:(rt::Runtime*)processor zoom:(int)percent link:(ZoomLink)link;
-(void)detach;
-(void)applyZoom:(int)percent;
-(void)refresh:(BOOL)force;
@end

@implementation AK1RERANDInternal181View {
    rt::Panel _input;
    rt::Canvas _canvas;
    ZoomLink _zoom;
    NSTimer* _timer;
    NSSavePanel* _openPanel;
    NSURL* _presetURL;
    Preset _lastPreset;
    unsigned _presetRevision;
    int _period;
    BOOL _ctrlClick;
    NSTextField* _seedField;
    id _seedKeys;
    unsigned _seedRevision;
    Wave _seedWave;
    double _seedOrigin;
    Values _lastValues;
    int _lastLane;
    bool _lastLive,_lastRun,_lastEnabled,_lastConfirmation,_lastRepeatPlaying;
    double _lastMotion,_lastTrace,_lastBpm,_lastBar;
    uint32_t _scopeRevision;
}
-(BOOL)isFlipped{return YES;}
-(BOOL)isOpaque{return YES;}
-(BOOL)acceptsFirstResponder{return YES;}
-(BOOL)acceptsFirstMouse:(NSEvent*)e{(void)e;return YES;}
-(BOOL)mouseDownCanMoveWindow{return NO;}
-(instancetype)initWithProcessor:(rt::Runtime*)processor zoom:(int)percent link:(ZoomLink)link{
    self=[super initWithFrame:NSRect{NSZeroPoint,panelSize(percent)}];
    if(!self)return nil;
    _input.bind(processor);_zoom=link;
    _lastLane=-2;_lastTrace=-1;
    self.autoresizesSubviews=NO;self.autoresizingMask=NSViewNotSizable;
    [self setBounds:NSMakeRect(0,0,sml::width,sml::height)];
    self.wantsLayer=YES;
    self.layerContentsRedrawPolicy=NSViewLayerContentsRedrawOnSetNeedsDisplay;
    [self setAccessibilityLabel:@"RE RAND Tool"];
    [self registerForDraggedTypes:@[NSPasteboardTypeFileURL]];
    _canvas.changePalette(reui::colors(rt::skins().current));
    [self refresh:YES];
    return self;
}
-(void)applyZoom:(int)percent{
    [self setFrameSize:panelSize(percent)];
    const auto artwork=NSMakeRect(0,0,sml::width,sml::height);
    if(!NSEqualRects(self.bounds,artwork))self.bounds=artwork;
    [self.window invalidateCursorRectsForView:self];
    self.needsDisplay=YES;
}
-(void)resetCursorRects{
    [super resetCursorRects];
    if(_input.runtime&&hasSeed(_input.runtime->knobs.active())){
        [self addCursorRect:rt::rect(rt::seedTitle) cursor:NSCursor.IBeamCursor];
        [self addCursorRect:rt::rect(rt::seedEntry) cursor:NSCursor.IBeamCursor];
        [self addCursorRect:rt::rect(rt::seedArrow) cursor:NSCursor.pointingHandCursor];
        [self addCursorRect:rt::rect(rt::repeatBox) cursor:NSCursor.pointingHandCursor];
    }
    for(auto b:{display::open,display::save,display::menu,rt::buttons[rt::MapButton]})
        [self addCursorRect:rt::rect(b) cursor:NSCursor.pointingHandCursor];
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
    NSTextField* field=[[NSTextField alloc] initWithFrame:rt::rect(rt::seedEntry)];
    field.cell=[[AK1RERAND181SeedCell alloc] initTextCell:@""];
    field.bordered=NO;field.bezeled=NO;field.focusRingType=NSFocusRingTypeNone;
    // usesSingleLineMode pins the baseline to the system control font
    // (13 or 14 units in different hosts). Let Inter set the line metrics.
    field.editable=YES;field.selectable=YES;
    field.cell.wraps=NO;field.cell.scrollable=YES;field.maximumNumberOfLines=1;
    field.font=rt::panelFont(false);
    field.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    field.drawsBackground=YES;
    field.backgroundColor=rt::rgb(_canvas.t.screen);
    field.textColor=rt::rgb(_canvas.t.cyan);
    field.wantsLayer=YES;field.layer.cornerRadius=3;field.layer.borderWidth=1;
    field.layer.borderColor=field.textColor.CGColor;
    field.stringValue=[NSString stringWithFormat:@"%d",int(plain(Seed,_seedOrigin))];
    field.toolTip=@"Seed 0–65535. Return to apply, Esc to cancel.";
    [field setAccessibilityLabel:@"Seed, 0 to 65535"];
    _seedField=field;field.delegate=self;
    [self addSubview:field];
    [field selectText:nil];
    if(!field.currentEditor){[self finishSeed:-1];return;}
    // FL claims Escape and menu shortcuts before the embedded field editor.
    // Keep text editing actions local to this field while it has focus.
    __weak AK1RERANDInternal181View* weakSelf=self;
    _seedKeys=[NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^NSEvent*(NSEvent* e){
        AK1RERANDInternal181View* panel=weakSelf;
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
    __weak AK1RERANDInternal181View* weakSelf=self;
    _timer=[NSTimer timerWithTimeInterval:ms*.001 repeats:YES block:^(NSTimer* t){
        AK1RERANDInternal181View* view=weakSelf;
        if(view)[view onTick];else [t invalidate];
    }];
    _timer.tolerance=ms>=60?.012:.001;
    [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
}
-(void)viewWillMoveToWindow:(NSWindow*)window{
    [self finishSeed:-1];
    [_openPanel cancel:nil];_openPanel=nil;
    [NSNotificationCenter.defaultCenter removeObserver:self];
    [self cadence:0];_input.cancel();
    [super viewWillMoveToWindow:window];
}
-(void)viewDidMoveToWindow{
    [super viewDidMoveToWindow];
    if(!_input.runtime||!self.window)return;
    NSNotificationCenter* nc=NSNotificationCenter.defaultCenter;
    [nc addObserver:self selector:@selector(skinChanged:) name:rt::skinChange object:nil];
    _canvas.changePalette(reui::colors(rt::skins().current));
    for(NSString* key in @[NSWindowDidResignKeyNotification,NSWindowWillCloseNotification,
                          NSWindowDidMiniaturizeNotification]){
        [nc addObserver:self selector:@selector(lostFocus:) name:key object:self.window];
    }
    [nc addObserver:self selector:@selector(visibilityChanged:) name:NSWindowDidChangeOcclusionStateNotification object:self.window];
    [self refresh:YES];
}
-(void)lostFocus:(NSNotification*)notification{
    if(notification)[self finishSeed:-1];
    _ctrlClick=NO;_input.cancel();[self refresh:NO];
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
    [_openPanel cancel:nil];_openPanel=nil;
    [self unregisterDraggedTypes];
    [self cadence:0];[NSNotificationCenter.defaultCenter removeObserver:self];
    _input.bind(nullptr);_zoom={};
    [self removeFromSuperview];
}
-(void)dealloc{
    if(_seedKeys)[NSEvent removeMonitor:_seedKeys];
    [_timer invalidate];[NSNotificationCenter.defaultCenter removeObserver:self];
}
-(void)refresh:(BOOL)force{
    auto* r=_input.runtime;if(!r)return;
    if(_input.checkRevision())force=YES;
    if(_seedField&&![self seedStillCurrent])[self finishSeed:-1];
    const bool live=rt::tracing(*r),run=r->requested.load(),enabled=r->enabled.load();
    const int lane=r->lane.load();
    const Values v=r->knobs.snapshot();
    if(v[Waveform]!=_lastValues[Waveform]){
        _input.focus=-1;
        [self.window invalidateCursorRectsForView:self];
    }
    const int feedback=_input.drag>=0?_input.drag:_input.focus;
    const bool repeatPlaying=v[Repeat]>.5&&v[Sync]<.5&&hasSeed(waveAt(v[Waveform]))&&r->playing.load();
    const double bpm=r->lastBpm.load(),bar=r->lastBar.load();
    const bool changed=v!=_lastValues;
    const unsigned dials=changed?rt::changedDials(_lastValues,v):0;
    const bool full=force||_canvas.pressed!=_input.pressed()||_canvas.dragging!=feedback||
        repeatPlaying!=_lastRepeatPlaying||(changed&&!dials)||bpm!=_lastBpm||bar!=_lastBar||
        live!=_lastLive||run!=_lastRun||enabled!=_lastEnabled||lane!=_lastLane;
    const double now=CACurrentMediaTime(),at=r->clock.now();
    uint32_t changes=r->scope.changes.load();
    if(changes!=_scopeRevision||live!=_lastLive)_lastMotion=now;
    const bool moving=live&&(changes!=_scopeRevision||now-_lastMotion<=Scope::seconds+.05);
    const bool trace=moving&&(changes!=_scopeRevision||at!=_lastTrace);
    if(self.window){
        [self cadence:rt::paintInterval(moving||_input.drag>=0,[self visible])];
    }
    if(full)self.needsDisplay=YES;
    else{
        if(_input.pendingClear!=_lastConfirmation)[self setNeedsDisplayInRect:rt::mapBounds];
        if(trace||(!live&&dials))[self setNeedsDisplayInRect:rt::waveBounds];
        for(int i=0;i<3;++i)if(dials&(1u<<i))[self setNeedsDisplayInRect:rt::dialBounds[i]];
    }
    if(full||trace)_lastTrace=at;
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
    _canvas.enabled=!c.bypassed;
    _canvas.pressed=_input.pressed();_canvas.dragging=_input.drag>=0?_input.drag:_input.focus;
    // Normal playback invalidates only the scope. The title remains static.
    const NSRect* rects=nullptr;NSInteger count=0;
    [self getRectsBeingDrawn:&rects count:&count];
    if(!rects||count<=0){rects=&dirty;count=1;}
    bool wave=false,expanded=false,button=false,full=false;
    unsigned dials=0;
    for(NSInteger i=0;i<count;i++){
        const auto part=rects[i];
        if(rt::inside(part,rt::waveBounds)){
            wave=true;expanded|=!NSContainsRect(rt::waveBounds,part);
        }
        else if(rt::inside(part,rt::mapBounds))button=true;
        else{
            int k=0;while(k<3&&!rt::inside(part,rt::dialBounds[k]))++k;
            if(k==3){full=true;break;}
            dials|=1u<<k;
        }
    }
    if(full)_canvas.full(*r,values,c,_input.pendingClear);
    else{
        if(wave)_canvas.waveform(*r,c,expanded);
        if(button){
            _canvas.box(NSInsetRect(rt::mapBounds,-rt::bleed,-rt::bleed),_canvas.t.screen);
            _canvas.mapState(_input.pendingClear,c.wave);
        }
        if(dials){
            for(int i=0;i<3;++i)if(dials&(1u<<i))
                _canvas.box(NSInsetRect(rt::dialBounds[i],-rt::bleed,-rt::bleed),_canvas.t.body);
            for(int i=0;i<3;++i)if(dials&(1u<<i))_canvas.knob(i,values,c);
            if(dials&1u)_canvas.line(105,311,119,311,_canvas.t.divider,1.5);
        }
        if(button||dials)_canvas.gesture(c);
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
    }else return;
    [self refresh:YES];
}
-(NSMenu*)waveMenu{
    auto* r=_input.runtime;if(!r)return nil;
    const auto active=r->knobs.active();
    const auto revision=r->revision.load();
    NSMenu* m=[[NSMenu alloc]initWithTitle:@"Waveform"];
    for(Wave w:{Wave::Sine,Wave::Up,Wave::Down,Wave::Triangle,Wave::Square,Wave::Random,Wave::Bin,Wave::Stray,Wave::Glider}){
        const unsigned i=unsigned(w);
        NSMenuItem* item=[[NSMenuItem alloc]initWithTitle:@(waves[i]) action:@selector(selectMode:) keyEquivalent:@""];
        item.target=self;item.tag=i;item.image=waveIcon(Wave(i));item.representedObject=@(revision);
        if(Wave(i)==active)item.state=NSControlStateValueOn;
        [m addItem:item];
    }
    return m;
}
-(void)skinChanged:(NSNotification*)notification{
    (void)notification;
    if(!_input.runtime)return;
    _canvas.changePalette(reui::colors(rt::skins().current));
    if(_seedField){
        _seedField.backgroundColor=rt::rgb(_canvas.t.screen);
        _seedField.textColor=rt::rgb(_canvas.t.cyan);
        _seedField.layer.borderColor=_seedField.textColor.CGColor;
    }
    [self refresh:YES];
}
-(BOOL)applySkinURL:(NSURL*)url{
    if(!_input.runtime||!rt::skinURL(url))return NO;
    BOOL scoped=[url startAccessingSecurityScopedResource];
    const bool applied=rt::skins().importFile(url);
    if(scoped)[url stopAccessingSecurityScopedResource];
    _input.report(applied?"RE RAND Tool skin applied":"Invalid .rertskin file. Choose a Dark or Light skin.");
    return applied;
}
-(NSURL*)fileDrop:(id<NSDraggingInfo>)sender{
    if(!_input.runtime||!(sender.draggingSourceOperationMask&NSDragOperationCopy))return nil;
    NSPasteboard* pb=sender.draggingPasteboard;
    NSArray<NSURL*>* urls=[pb readObjectsForClasses:@[NSURL.class] options:@{NSPasteboardURLReadingFileURLsOnlyKey:@YES}];
    if(urls.count!=1)return nil;
    NSURL* url=urls.firstObject;
    return rt::skinURL(url)||rt::presetURL(url)?url:nil;
}
-(NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender{
    return [self fileDrop:sender]?NSDragOperationCopy:NSDragOperationNone;
}
-(BOOL)performDragOperation:(id<NSDraggingInfo>)sender{
    NSURL* url=[self fileDrop:sender];
    return rt::skinURL(url)?[self applySkinURL:url]:[self loadPresetURL:url];
}
-(BOOL)loadPresetURL:(NSURL*)url{
    if(!_input.runtime||!rt::presetURL(url))return NO;
    Preset p;
    BOOL scoped=[url startAccessingSecurityScopedResource];
    bool ok=rt::readPreset(url,p);
    if(scoped)[url stopAccessingSecurityScopedResource];
    if(!ok){_input.report("Cannot read this RE RAND Tool preset. Settings were retained.");return NO;}
    [self finishSeed:-1];_input.cancel();
    if(!_input.runtime||!_input.runtime->applyPreset(p))return NO;
    _presetURL=url.URLByStandardizingPath;_lastPreset=p;_presetRevision=_input.runtime->revision.load();
    [self refresh:YES];
    _input.report("Preset loaded");return YES;
}
-(BOOL)writePreset:(const Preset&)p toURL:(NSURL*)url{
    if(!_input.runtime||!rt::presetURL(url))return NO;
    BOOL scoped=[url startAccessingSecurityScopedResource];
    bool ok=rt::savePreset(url,p);
    if(scoped)[url stopAccessingSecurityScopedResource];
    if(ok&&_input.runtime){
        _presetURL=url.URLByStandardizingPath;_lastPreset=p;_presetRevision=_input.runtime->revision.load();
    }
    _input.report(ok?"Preset saved":"Could not save the preset. Check the folder and permissions.");
    return ok;
}
-(BOOL)savePresetURL:(NSURL*)url{
    return _input.runtime&&[self writePreset:Preset::capture(_input.runtime->knobs) toURL:url];
}
-(BOOL)selectPresetFolder:(NSURL*)folder{
    if(!_input.runtime)return NO;
    BOOL ok=rt::library().choose(folder);
    _input.report(ok?"Preset folder set":"Cannot use that preset folder.");
    return ok;
}
-(NSURL*)presetFolder{return rt::library().folder();}
-(void)folderError{
    _input.report("Reconnect the drive or select Choose Preset Folder.");
    if(!self.window.isVisible||self.window.attachedSheet)return;
    NSAlert* alert=[NSAlert new];
    alert.messageText=@"Preset folder unavailable";
    alert.informativeText=@"Reconnect the drive or use Choose Preset Folder… to select an accessible folder. Your presets have not been moved.";
    [alert beginSheetModalForWindow:self.window completionHandler:nil];
}
-(void)fileDialog:(NSMenuItem*)sender{
    if(!_input.runtime||!self.window||_openPanel||self.window.attachedSheet)return;
    const auto kind=sender.tag;
    if(kind==ShowFolder){
        NSURL* url=rt::library().folder(true);
        if(!url||![NSWorkspace.sharedWorkspace openURL:url])[self folderError];
        return;
    }
    if(kind==DefaultFolder){[self selectPresetFolder:nil];return;}
    if(kind!=LoadPreset&&kind!=SavePreset&&kind!=ChooseFolder&&kind!=LoadSkin)return;
    // Capture at the click, before the user names the file. Host automation
    // can keep running for as long as the Save sheet stays open.
    const Preset snapshot=kind==SavePreset?Preset::capture(_input.runtime->knobs):Preset{};
    NSSavePanel* dialog=kind==SavePreset?NSSavePanel.savePanel:NSOpenPanel.openPanel;
    if(kind!=LoadSkin){
        NSURL* current=rt::library().folder(kind==SavePreset);
        if(kind==SavePreset&&!current){[self folderError];return;}
        if(current)dialog.directoryURL=current;
    }
    if(kind!=ChooseFolder){
        NSString* ext=kind==LoadSkin?@"rertskin":@"rertpreset";
        UTType* type=[UTType typeWithFilenameExtension:ext];
        if(type)dialog.allowedContentTypes=@[type];
        dialog.allowsOtherFileTypes=NO;
    }
    if(kind==SavePreset){
        dialog.title=@"Save RE RAND Tool Preset";
        const auto w=waveAt(snapshot.fields[run::parameterIndex(Waveform)]);
        dialog.nameFieldStringValue=[@(waves[unsigned(w)]) stringByAppendingPathExtension:@"rertpreset"];
        dialog.canCreateDirectories=YES;dialog.extensionHidden=NO;
    }else{
        NSOpenPanel* picker=(NSOpenPanel*)dialog;
        picker.title=kind==LoadSkin?@"Load RE RAND Tool Skin":kind==ChooseFolder?@"Choose Preset Folder":@"Load RE RAND Tool Preset";
        picker.canChooseFiles=kind!=ChooseFolder;picker.canChooseDirectories=kind==ChooseFolder;
        picker.canCreateDirectories=kind==ChooseFolder;picker.allowsMultipleSelection=NO;picker.resolvesAliases=YES;
        if(kind==ChooseFolder)picker.prompt=@"Choose";
    }
    _openPanel=dialog;
    const auto rev=_input.runtime->revision.load();
    __weak AK1RERANDInternal181View* weakSelf=self;
    __weak NSSavePanel* weakPanel=dialog;
    [dialog beginSheetModalForWindow:self.window completionHandler:^(NSModalResponse response){
        AK1RERANDInternal181View* panel=weakSelf;
        if(!panel||!panel->_openPanel||panel->_openPanel!=weakPanel)return;
        NSURL* path=panel->_openPanel.URL;panel->_openPanel=nil;
        if(response!=NSModalResponseOK||!path||!panel->_input.runtime)return;
        if(kind==LoadSkin)[panel applySkinURL:path];
        else if(kind==ChooseFolder)[panel selectPresetFolder:path];
        else if(rev!=panel->_input.runtime->revision.load())panel->_input.report("The project changed. Reopen the preset dialog.");
        else if(kind==LoadPreset)[panel loadPresetURL:path];
        else if(kind==SavePreset)[panel writePreset:snapshot toURL:path];
    }];
}
-(void)quickLoad:(NSMenuItem*)item{
    if(!_input.runtime||item.tag!=_input.runtime->revision.load()||
       ![item.representedObject isKindOfClass:NSURL.class])return;
    [self loadPresetURL:item.representedObject];
}
-(void)addFileItem:(NSMenu*)menu name:(NSString*)name kind:(NSInteger)kind{
    NSMenuItem* item=[menu addItemWithTitle:name action:@selector(fileDialog:) keyEquivalent:@""];
    item.target=self;item.tag=kind;
}
-(void)addPresetItems:(NSMenu*)menu{
    [self addFileItem:menu name:@"Load Preset…" kind:LoadPreset];
    [self addFileItem:menu name:@"Save Preset…" kind:SavePreset];
    [self addFileItem:menu name:@"Show Preset Folder" kind:ShowFolder];
    [self addFileItem:menu name:@"Choose Preset Folder…" kind:ChooseFolder];
    if(rt::library().configured)[self addFileItem:menu name:@"Use Default Preset Folder" kind:DefaultFolder];
}
// Hot-swap is a list of sounds. File management stays in the device menu.
-(Preset)initialSettings{
    return Preset::capture(Parameters{});
}
-(void)restoreDefaults:(NSMenuItem*)sender{
    auto* r=_input.runtime;
    if(!r||sender.tag!=r->revision.load())return;
    [self finishSeed:-1];_input.cancel();
    if(_input.runtime==r&&r->applyPreset(self.initialSettings)){
        _presetURL=nil;[self refresh:YES];
    }
}
-(NSMenuItem*)addInitialize:(NSMenu*)menu name:(NSString*)name{
    NSMenuItem* item=[menu addItemWithTitle:name action:@selector(restoreDefaults:) keyEquivalent:@""];
    item.target=self;item.tag=_input.runtime->revision.load();
    return item;
}
-(NSMenu*)presetMenu{
    auto* r=_input.runtime;if(!r)return nil;
    NSMenu* m=[[NSMenu alloc]initWithTitle:@"Presets"];
    const auto revision=r->revision.load();
    const auto current=Preset::capture(r->knobs);
    auto matches=[&](const Preset& p){return current.fields==p.fields&&current.legacyOrigin==p.legacyOrigin;};
    NSMenuItem* initial=[self addInitialize:m name:@"Default"];
    NSArray<NSURL*>* files=rt::library().presets();
    if(files.count){
        [m addItem:NSMenuItem.separatorItem];
        NSMenuItem* header=[m addItemWithTitle:@"User Presets" action:nil keyEquivalent:@""];
        header.enabled=NO;
    }
    const BOOL recent=_presetURL&&_presetRevision==revision&&matches(_lastPreset);
    BOOL chosen=NO;
    for(NSURL* url in files){
        NSMenuItem* item=[m addItemWithTitle:url.lastPathComponent.stringByDeletingPathExtension
                                      action:@selector(quickLoad:) keyEquivalent:@""];
        item.target=self;item.representedObject=url;item.tag=revision;item.indentationLevel=1;
        if(recent&&[url.URLByStandardizingPath.path isEqualToString:_presetURL.path]){
            item.state=NSControlStateValueOn;chosen=YES;
        }
    }
    if(!chosen&&matches(self.initialSettings))initial.state=NSControlStateValueOn;
    return m;
}
-(void)chooseAppearance:(NSMenuItem*)item{
    if(!_input.runtime)return;
    if(item.tag==0||item.tag==1)rt::skins().select(rt::Theme(item.tag));
    else if(_zoom.select)_zoom.select(_zoom.token,int(item.tag));
}
-(NSMenu*)settingsMenu{
    if(!_input.runtime)return nil;
    NSMenu* root=[[NSMenu alloc] initWithTitle:@"RE RAND Tool"];
    [self addPresetItems:root];
    [root addItem:NSMenuItem.separatorItem];
    auto submenu=[&](NSString* title){
        NSMenu* list=[[NSMenu alloc] initWithTitle:title];
        NSMenuItem* item=[root addItemWithTitle:title action:nil keyEquivalent:@""];
        [root setSubmenu:list forItem:item];return list;
    };
    [self addInitialize:root name:@"Initialize RE RAND Tool"];
    [root addItem:NSMenuItem.separatorItem];
    const bool light=rt::skins().current==rt::Theme::Light;
    NSMenuItem* theme=[root addItemWithTitle:@"Light Theme" action:@selector(chooseAppearance:) keyEquivalent:@""];
    theme.target=self;theme.tag=light?0:1;
    if(light)theme.state=NSControlStateValueOn;
    [self addFileItem:root name:@"Load Skin…" kind:LoadSkin];
    if(_zoom.select){
        NSMenu* sizes=submenu(@"Zoom");
        const int w=int(std::lround(self.frame.size.width));
        for(int z:reui::zoomValues){
            NSString* title=[NSString stringWithFormat:@"%d%%",z];
            NSMenuItem* item=[sizes addItemWithTitle:title action:@selector(chooseAppearance:) keyEquivalent:@""];
            item.target=self;item.tag=z;
            if(reui::pointsAt(sml::width,z)==w)item.state=NSControlStateValueOn;
        }
    }
    return root;
}
-(void)startMouse:(NSEvent*)event right:(BOOL)right{
    if(!_input.runtime)return;
    NSPoint p=[self convertPoint:event.locationInWindow fromView:nil];
    // A direct randomize while typing replaces the draft in a single edit.
    if(_seedField&&!right&&rt::seedArrow.contains(int(p.x),int(p.y)))[self finishSeed:-1];
    [self.window makeFirstResponder:self];
    const int x=int(std::floor(p.x)),y=int(std::floor(p.y));
    if(display::open.contains(x,y)||display::save.contains(x,y)){
        _input.cancel();[self refresh:NO];
        if(!self.window.isVisible)return;
        if(right){
            [NSMenu popUpContextMenu:self.settingsMenu withEvent:event forView:self];
        }else if(display::open.contains(x,y)){
            NSMenu* items=self.presetMenu;
            [items popUpMenuPositioningItem:nil atLocation:NSMakePoint(display::open.x,40) inView:self];
        }else{
            NSMenuItem* save=[NSMenuItem new];save.tag=SavePreset;[self fileDialog:save];
        }
        return;
    }
    // The title is neutral. Clicking it cannot alter a mapping or selection.
    if(display::menu.contains(x,y)||display::title.contains(x,y)){
        _input.cancel();[self refresh:NO];
        if(right||display::menu.contains(x,y)){
            if(self.window.isVisible)[NSMenu popUpContextMenu:self.settingsMenu withEvent:event forView:self];
        }
        return;
    }
    _input.down(x,y,event.clickCount>=2,right,event.locationInWindow.y);
    [self refresh:NO];
}
-(void)mouseDown:(NSEvent*)event{
    _ctrlClick=(event.modifierFlags&NSEventModifierFlagControl)!=0;
    [self startMouse:event right:_ctrlClick];
}
-(void)rightMouseDown:(NSEvent*)event{
    _ctrlClick=NO;[self startMouse:event right:YES];
}
-(void)mouseDragged:(NSEvent*)event{
    if(!_input.runtime||_ctrlClick||_input.drag<0)return;
    _input.move(event.locationInWindow.y,(event.modifierFlags&NSEventModifierFlagShift)!=0);
    [self refresh:NO];
}
-(void)finishMouse:(NSEvent*)event right:(BOOL)right{
    NSPoint p=[self convertPoint:event.locationInWindow fromView:nil];
    _ctrlClick=NO;
    const auto menu=_input.up(int(std::floor(p.x)),int(std::floor(p.y)),right);
    [self refresh:NO];
    if(menu==rt::Menu::SeedInput){[self beginSeed];return;}
    if(menu==rt::Menu::Waveform&&self.window.isVisible){
        NSMenu* list=[self waveMenu];
        const auto b=rt::buttons[rt::MapButton];
        [list popUpMenuPositioningItem:nil atLocation:NSMakePoint(b.x,b.y+b.h+2) inView:self];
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
    // the fixed 528 x 384 hit-test / paint coordinate system.
    NSView* hostView=nil;
    AK1RERANDInternal181View* panel=nil;
    int zoomPercent=zoom::normal;
    ~Editor()override{display(nullptr);}
    static void chooseZoom(void* ptr,int percent)noexcept{
        auto& e=*static_cast<Editor*>(ptr);
        if(!e.panel||!e.editor||!zoom::supported(percent)||percent==e.zoomPercent)return;
        e.zoomPercent=percent;
        [e.hostView setFrameSize:panelSize(percent)];
        [e.panel applyZoom:percent];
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
            panel=[[AK1RERANDInternal181View alloc]initWithProcessor:this zoom:zoomPercent link:ZoomLink{this,chooseZoom}];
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
