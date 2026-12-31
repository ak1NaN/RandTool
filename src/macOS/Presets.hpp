#pragma once
#include "LocalFiles.hpp"
#include "../core/Preset.hpp"

namespace sml::mac {
inline bool presetURL(NSURL* url){return localExtension(url,@"rertpreset");}
inline bool readPreset(NSURL* url,Preset& result){
    if(!presetURL(url))return false;
    NSData* data=readSmallFile<Preset::size>(url);
    return Preset::decode(data.bytes,data.length,result);
}
inline bool savePreset(NSURL* url,const Preset& p){
    if(!presetURL(url)||!p.valid()||!url.fileSystemRepresentation)return false;
    struct stat st{};
    if(lstat(url.fileSystemRepresentation,&st)==0){
        if(!S_ISREG(st.st_mode))return false;
    }else if(errno!=ENOENT)return false;
    const auto bytes=p.encode();
    NSData* data=[NSData dataWithBytes:bytes.data() length:bytes.size()];
    return [data writeToURL:url options:NSDataWritingAtomic error:nil];
}
struct PresetLibrary {
    NSUserDefaults* prefs=nil;
    NSURL* configured=nil;
    explicit PresetLibrary(NSUserDefaults* defaults):prefs(defaults){
        id path=[prefs objectForKey:@"PresetDirectory"];
        if([path isKindOfClass:NSString.class]&&[path isAbsolutePath])
            configured=[NSURL fileURLWithPath:path isDirectory:YES];
    }
    static NSURL* defaultFolder(){
        return [NSURL fileURLWithPath:[NSHomeDirectory() stringByAppendingPathComponent:
            @"Library/Audio/Presets/ak1NaN/RE RAND Tool"] isDirectory:YES];
    }
    static bool usable(NSURL* folder){
        if(!localFileURL(folder))return false;
        NSFileManager* fm=NSFileManager.defaultManager;
        BOOL directory=NO;
        return [fm fileExistsAtPath:folder.path isDirectory:&directory]&&directory&&[fm isReadableFileAtPath:folder.path];
    }
    bool choose(NSURL* folder){
        if(folder&&!usable(folder))return false;
        configured=folder.URLByStandardizingPath;
        if(configured)[prefs setObject:configured.path forKey:@"PresetDirectory"];
        else [prefs removeObjectForKey:@"PresetDirectory"];
        return true;
    }
    NSURL* folder(bool create=false)const{
        NSURL* url=configured?:defaultFolder();
        // Never recreate a missing custom directory or silently fall back:
        // an unplugged disk can otherwise leave files in a different place.
        if(!configured&&create&&!usable(url))
            [NSFileManager.defaultManager createDirectoryAtURL:url withIntermediateDirectories:YES attributes:nil error:nil];
        return usable(url)?url:nil;
    }
    NSArray<NSURL*>* presets()const{
        NSURL* root=folder();if(!root)return @[];
        NSFileManager* fm=NSFileManager.defaultManager;
        NSArray* keys=@[NSURLIsRegularFileKey,NSURLIsSymbolicLinkKey];
        NSDirectoryEnumerator* files=[fm enumeratorAtURL:root includingPropertiesForKeys:keys
             options:(NSDirectoryEnumerationSkipsHiddenFiles|NSDirectoryEnumerationSkipsSubdirectoryDescendants|
                      NSDirectoryEnumerationSkipsPackageDescendants) errorHandler:nil];
        NSMutableArray<NSURL*>* list=[NSMutableArray array];
        // Keep huge collections accessible via Load Preset… without making
        // the quick menu unbounded or reading the contents of each file.
        int visited=0;
        for(NSURL* file in files){
            if(++visited>2048||list.count>=128)break;
            if(!presetURL(file))continue;
            NSDictionary* values=[file resourceValuesForKeys:keys error:nil];
            if([values[NSURLIsRegularFileKey] boolValue]&&![values[NSURLIsSymbolicLinkKey] boolValue])[list addObject:file];
        }
        [list sortUsingComparator:^NSComparisonResult(NSURL* a,NSURL* b){
            return [a.lastPathComponent localizedStandardCompare:b.lastPathComponent];
        }];
        return list;
    }
};
inline PresetLibrary& library(){
    static PresetLibrary settings(preferences());
    return settings;
}
}
