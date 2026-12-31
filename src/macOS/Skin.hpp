#pragma once
#include "LocalFiles.hpp"
#include "../core/REStyle.hpp"

namespace sml::mac {
using reui::Color;
using reui::Theme;
using reui::Palette;
using reui::dark;
inline NSColor* rgb(Color c){
    return [NSColor colorWithSRGBRed:((c>>16)&255)/255. green:((c>>8)&255)/255. blue:(c&255)/255. alpha:1.];
}
// A .rertskin is a versioned theme selection, never a resource path.
constexpr NSUInteger skinLimit=1024;
inline NSString* const skinChange=@"com.ak1nan.rerandtool.SkinChanged";
inline bool parseSkin(NSData* data,Theme& result){
    if(!data.length||data.length>skinLimit)return false;
    NSDictionary* d=[NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
    if(![d isKindOfClass:NSDictionary.class]||d.count!=2||![d[@"format"] isEqual:@"RE RAND Tool Skin 1"])return false;
    if([d[@"theme"] isEqual:@"light"])result=Theme::Light;
    else if([d[@"theme"] isEqual:@"dark"])result=Theme::Dark;
    else return false;
    return true;
}
inline bool skinURL(NSURL* url){
    return localExtension(url,@"rertskin");
}
inline NSData* readSkin(NSURL* url){
    return skinURL(url)?readSmallFile<skinLimit>(url):nil;
}
// One local preference for all panels, entirely outside the audio state.
struct SkinStore {
    Theme current=Theme::Dark;
    NSUserDefaults* prefs=nil;
    explicit SkinStore(NSUserDefaults* source):prefs(source){
        if([prefs integerForKey:@"Theme"]==int(Theme::Light))current=Theme::Light;
    }
    void select(Theme theme){
        if(current==theme)return;
        current=theme;
        [prefs setInteger:int(current) forKey:@"Theme"];
        [NSNotificationCenter.defaultCenter postNotificationName:skinChange object:nil];
    }
    bool importFile(NSURL* url){
        Theme choice{};
        if(!parseSkin(readSkin(url),choice))return false;
        select(choice);return true;
    }
};
inline SkinStore& skins(){
    static SkinStore store(preferences());
    return store;
}
}
