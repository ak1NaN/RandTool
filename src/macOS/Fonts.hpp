#pragma once
#import <AppKit/AppKit.h>
#include "../core/REStyle.hpp"
#import <CoreText/CoreText.h>
extern "C" {
    extern const unsigned char reRandRegular[],reRandBold[];
    extern const uint32_t reRandRegularLength,reRandBoldLength;
}
namespace sml::mac {
// These are the Inter subsets used by the Windows VOCO Tool editor.
// The font data may outlive a dynamic library if the system caches a glyph.
inline NSFont* privateFont(const unsigned char* bytes,uint32_t length,int size){
    NSData* data=[NSData dataWithBytes:bytes length:length];
    CGDataProviderRef provider=CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
    if(!provider)return nil;
    CGFontRef face=CGFontCreateWithDataProvider(provider);
    CGDataProviderRelease(provider);
    if(!face)return nil;
    CTFontRef font=CTFontCreateWithGraphicsFont(face,size,nullptr,nullptr);
    CGFontRelease(face);
    return (__bridge_transfer NSFont*)font;
}
inline NSFont* panelFont(bool strong){
    static NSFont* regular=privateFont(reRandRegular,reRandRegularLength,reui::textSize);
    static NSFont* bold=privateFont(reRandBold,reRandBoldLength,reui::titleSize);
    return (strong?bold:regular)?:[NSFont systemFontOfSize:(strong?reui::titleSize:reui::textSize) weight:strong?NSFontWeightMedium:NSFontWeightRegular];
}
}
