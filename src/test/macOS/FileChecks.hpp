#pragma once
// The real editor receives an isolated pasteboard. No user documents,
// system pasteboard or saved FL preferences are touched by this host.
@interface RERTFileDropTest : NSObject
@property(nonatomic,strong) NSPasteboard* draggingPasteboard;
@property(nonatomic) NSDragOperation draggingSourceOperationMask;
@end
@implementation RERTFileDropTest
@end
namespace {
void portablePresets(){
    using namespace sml;
    Parameters p;Preset target;
    for(unsigned i=0;i<waveCount;++i){
        p.set(Waveform,i/8.);p.set(Jitter,i/10.);p.set(Smooth,1.-i/10.);
    }
    p.setFor(LegacyOrigin,1.,Wave::Random);p.set(Seed,1.);
    p.set(WaveShape,.375);p.set(Steps,fromPlain(Steps,14));
    auto state=Preset::capture(p);auto bytes=state.encode();
    assert(bytes.size()==300&&state.valid());
    assert(Preset::decode(bytes.data(),bytes.size(),target)&&target.legacyOrigin&&target.fields==state.fields);
    Parameters q;target.apply(q);
    assert(Preset::capture(q).encode()==bytes);
    for(size_t n=0;n<bytes.size();++n){
        assert(!Preset::decode(bytes.data(),n,target));
        auto damaged=bytes;damaged[n]^=1u;
        assert(!Preset::decode(damaged.data(),damaged.size(),target));
        assert(target.encode()==bytes);
    }
    for(unsigned i=0;i<Preset::entries;++i)for(double bad:{-1.,1.1,double(NAN),double(INFINITY)}){
        auto changed=state;changed.fields[i]=bad;auto data=changed.encode();
        assert(!Preset::decode(data.data(),data.size(),target));
    }
    for(Id id:{Sync,Hold,Waveform,Seed,Phase,Steps}){
        auto invalid=state;invalid.fields[run::parameterIndex(id)]=.1111111;
        assert(!invalid.valid());
    }
    std::puts("PASS  300-byte portable preset, all 300 truncations, bit damage, invalid numbers, discrete values and nine texture banks");
}
void checkFiles(Factory make){
    using namespace sml;
    portablePresets();
    assert(!NSBundle.mainBundle.bundleIdentifier.length);
    auto fm=NSFileManager.defaultManager;
    NSURL* dir=[NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:
                [@"RE 测试 " stringByAppendingString:NSUUID.UUID.UUIDString]] isDirectory:YES];
    assert([fm createDirectoryAtURL:dir withIntermediateDirectories:NO attributes:nil error:nil]);
    auto path=[&](NSString* part){return [dir URLByAppendingPathComponent:part];};
    auto text=[&](NSString* file,NSString* value){
        NSURL* fileURL=path(file);
        assert([value writeToURL:fileURL atomically:YES encoding:NSUTF8StringEncoding error:nil]);return fileURL;
    };
    Host host{};
    Handle one(make(&host,20)),two(make(&host,40));
    auto a=one.get(),b=two.get();
    NSWindow* win=[[NSWindow alloc]initWithContentRect:NSMakeRect(0,0,1000,800)
        styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    win.releasedWhenClosed=NO;
    auto show=[&](Fx* f){
        f->Dispatcher(fl::ShowEditor,0,Word((__bridge void*)win.contentView));
        NSView* root=(__bridge NSView*)f->editor;
        assert(root.superview==win.contentView&&root.subviews.count==1);
        return root.subviews.firstObject;
    };
    NSView* first=show(a);
    NSView* second=show(b);
    NSMenu* sizes=[first.settingsMenu itemWithTitle:@"Zoom"].submenu;
    const int attached=host.resizes;
    [sizes performActionForItemAtIndex:[sizes indexOfItemWithTag:250]];
    assert(host.resizes==attached+1);
    assert(NSEqualSizes(first.frame.size,NSMakeSize(660,480)));
    assert(NSEqualSizes(second.frame.size,NSMakeSize(396,288)));
    assert(!host.edits&&!host.dirty);
    std::puts("PASS  Zoom is local to the selected editor and never edits the FL project");
    RERTFileDropTest* source=[RERTFileDropTest new];
    source.draggingPasteboard=NSPasteboard.pasteboardWithUniqueName;
    source.draggingSourceOperationMask=NSDragOperationCopy;
    auto drop=[&](NSView* v,NSArray<NSURL*>* urls,bool accepts=true){
        auto pb=source.draggingPasteboard;
        [pb clearContents];assert([pb writeObjects:urls]);
        id<NSDraggingInfo> sender=(id<NSDraggingInfo>)source;
        const auto op=[v draggingEntered:sender];assert(op==(accepts?NSDragOperationCopy:NSDragOperationNone));
        return [v performDragOperation:sender];
    };
    auto theme=[&](NSView* view,NSString* name){
        NSMenu* menu=view.settingsMenu;
        assert([menu itemWithTitle:@"Load Skin…"]&&[menu itemWithTitle:@"Light Theme"]);
        return [menu itemWithTitle:@"Light Theme"].state==([name isEqual:@"Light"]?NSControlStateValueOn:NSControlStateValueOff);
    };
    NSURL* light=text(@"亮色.rertskin",@"{\"format\":\"RE RAND Tool Skin 1\",\"theme\":\"light\"}");
    NSURL* dark=text(@"Dark.RERTSKIN",@"{\"format\":\"RE RAND Tool Skin 1\",\"theme\":\"dark\"}");
    const auto origA=dump(a),origB=dump(b);
    assert(theme(first,@"Dark")&&drop(first,@[light]));
    assert(theme(first,@"Light")&&theme(second,@"Light"));
    assert(!drop(first,@[light,dark],false));
    source.draggingSourceOperationMask=NSDragOperationMove;
    assert(!drop(first,@[dark],false));source.draggingSourceOperationMask=NSDragOperationCopy;
    assert(!drop(second,@[text(@"wrong.txt",@"dark")],false));
    for(NSString* invalid in @[@"[]",@"{",@"null",@"{\"theme\":1}",@"{\"format\":\"RE RAND Tool Skin 1\",\"theme\":\"purple\"}",
                              @"{\"format\":\"RE RAND Tool Skin 1\",\"theme\":\"dark\",\"path\":\"/tmp\"}"]){
        assert(!drop(second,@[text(@"bad.rertskin",invalid)])&&theme(first,@"Light"));
    }
    assert(![first applySkinURL:text(@"big.rertskin",[@"" stringByPaddingToLength:1025 withString:@" " startingAtIndex:0])]);
    assert([second applySkinURL:dark]&&theme(first,@"Dark")&&theme(second,@"Dark"));
    for(NSView* v in @[first,second]){
        NSMenu* menu=v.settingsMenu;
        assert([menu itemWithTitle:@"Initialize RE RAND Tool"]);
        NSMenu* list=v.presetMenu;assert([list itemWithTitle:@"Default"]);
        for(NSString* title in @[@"Load Preset…",@"Save Preset…",@"Show Preset Folder",@"Choose Preset Folder…"])
            assert([menu itemWithTitle:title]&&![list itemWithTitle:title]);
    }
    assert(![first selectPresetFolder:light]&&[first selectPresetFolder:dir]);
    assert(first.presetMenu.numberOfItems==1&&[first.presetMenu itemAtIndex:0].state==NSControlStateValueOn);
    assert([second.presetFolder.URLByStandardizingPath.path isEqualToString:dir.URLByStandardizingPath.path]);
    assert(![second selectPresetFolder:path(@"absent")]&&first.presetFolder);
    assert(!host.dirty&&!host.edits&&!host.kills&&dump(a)==origA&&dump(b)==origB);
    std::puts("PASS  file drop, Dark and Light across panels, invalid skins, multi-file rejection, no project edits");
    start(a);
    for(unsigned i=0;i<waveCount;++i){
        set(a,Waveform,int(i)*8192);set(a,Jitter,2100+i*7200);set(a,Smooth,61500-i*5500);
    }
    set(a,Waveform,int(Wave::Sine)*8192);set(a,Seed,55555);set(a,Phase,45870);
    set(a,Minimum,16502);set(a,Maximum,65492);set(a,Depth,36520);set(a,Offset,20000);
    set(a,Rate,59014);set(a,Sync,65536);set(a,Division,41020);set(a,Repeat,65536);
    set(a,WaveShape,55000);set(a,Steps,6541);set(a,Skew,4000);set(a,PulseWidth,46000);
    set(a,Hold,65536);set(a,Boost,65536);
    const auto saved=dump(a);
    auto prefix=[](Fx* f){
        run::Saved data{};auto bytes=dump(f);
        assert(bytes.size()>=sizeof data);std::memcpy(&data,bytes.data(),sizeof data);
        assert(data.magic==0x31544e52&&data.version==8);return data;
    };
    auto ten=path(@"RE 10.rertpreset"),twoURL=path(@"RE 2.rertpreset");
    assert([first savePresetURL:ten]&&[first savePresetURL:twoURL]);
    assert([[NSData dataWithContentsOfURL:ten] length]==Preset::size&&![first savePresetURL:path(@"oops.txt")]);
    auto symbolic=path(@"sym.rertpreset");
    assert([fm createSymbolicLinkAtURL:symbolic withDestinationURL:ten error:nil]);
    assert(![first loadPresetURL:symbolic]&&![first savePresetURL:symbolic]);
    NSMenu* before=first.presetMenu;assert(before.numberOfItems==5);
    assert([[before itemAtIndex:3].title isEqual:@"RE 2"]&&[[before itemAtIndex:4].title isEqual:@"RE 10"]);
    assert([before itemAtIndex:1].separatorItem&&[[before itemAtIndex:2].title isEqual:@"User Presets"]);
    assert([before itemAtIndex:3].state==NSControlStateValueOn&&[before itemAtIndex:4].state==NSControlStateValueOff);
    assert(![before itemWithTitle:@"Use Default Preset Folder"]&&![before itemWithTitle:@"Load Preset…"]);
    loadRecord(a,origA);start(a);set(a,Waveform,8192);auto changed=dump(a);
    [before performActionForItemAtIndex:3];assert(dump(a)==changed&&!host.dirty);
    [first.presetMenu performActionForItemAtIndex:3];assert(dump(a)==saved&&host.dirty==1&&host.edits>0);
    assert(dump(b)==origB);
    const int count=host.edits;
    assert([first loadPresetURL:ten]&&host.dirty==1&&host.edits==count);
    assert(drop(second,@[twoURL])&&host.dirty==2&&!prefix(b).run&&prefix(b).number!=prefix(a).number);
    for(unsigned i=0;i<waveCount;++i){
        set(a,Waveform,int(i)*8192);set(b,Waveform,int(i)*8192);
        for(auto id:listed)assert(get(a,id)==get(b,id));
    }
    loadRecord(b,origB);set(b,Waveform,0);auto old=multi(b);old.prefix.run=0;loadExtended(b,old);
    assert([second loadPresetURL:twoURL]&&!prefix(b).run&&prefix(b).outputs==8&&prefix(b).number==old.prefix.number);
    auto wide=dump(b);assert(wide.size()==560&&!memcmp(wide.data()+172,&old.tail,sizeof old.tail));
    auto another=path(@"另一个预设.rertpreset");assert([second savePresetURL:another]);
    assert([[NSData dataWithContentsOfURL:another] isEqual:[NSData dataWithContentsOfURL:ten]]);
    const auto marker=host.dirty;auto prior=dump(a);
    auto invalid=path(@"invalid.rertpreset");
    for(int size:{0,1,299,300,301,4096}){
        assert([[NSMutableData dataWithLength:size] writeToURL:invalid atomically:YES]);
        assert(!drop(first,@[invalid])&&dump(a)==prior&&host.dirty==marker);
    }
    assert(![first loadPresetURL:dark]&&!host.kills&&!host.changes&&host.first==255&&host.second==255);
    NSURL* moved=path(@"move");
    assert([fm createDirectoryAtURL:moved withIntermediateDirectories:NO attributes:nil error:nil]&&[first selectPresetFolder:moved]);
    assert([fm removeItemAtURL:moved error:nil]&&!second.presetFolder&&![fm fileExistsAtPath:moved.path]);
    NSMenu* reset=second.settingsMenu;auto index=[reset indexOfItemWithTitle:@"Use Default Preset Folder"];assert(index>=0);
    [reset performActionForItemAtIndex:index];assert(![first.settingsMenu itemWithTitle:@"Use Default Preset Folder"]);
    NSMenu* def=first.presetMenu;
    assert(def.numberOfItems>=1&&[[def itemAtIndex:0].title isEqual:@"Default"]);
    [def performActionForItemAtIndex:0];assert(dump(a)==changed&&!host.kills);
    assert([first.presetMenu itemAtIndex:0].state==NSControlStateValueOn);
    assert(get(a,Seed)==67&&get(a,Waveform)==8192);
    set(a,Waveform,0);assert([first.presetMenu itemAtIndex:0].state==NSControlStateValueOff);
    NSMenu* init=first.settingsMenu;
    [init performActionForItemAtIndex:[init indexOfItemWithTitle:@"Initialize RE RAND Tool"]];
    assert(dump(a)==changed&&!host.kills);
    [source.draggingPasteboard releaseGlobally];
    one.reset();two.reset();assert(!first.settingsMenu&&!second.presetMenu&&![first loadPresetURL:ten]&&![second applySkinURL:dark]);
    [win close];assert([fm removeItemAtURL:dir error:nil]);
    std::puts("PASS  preset save, read, drag, quick menu ordering, stale entries, missing folders, retained IDs, links, Run and 8-output state");
}
}
