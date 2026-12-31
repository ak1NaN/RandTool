#pragma once
#import <AppKit/AppKit.h>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
namespace sml::mac {
inline bool localFileURL(NSURL* url){
    return url.isFileURL&&(!url.host.length||[url.host isEqualToString:@"localhost"])&&url.path.isAbsolutePath;
}
inline bool localExtension(NSURL* url,NSString* suffix){
    return localFileURL(url)&&[url.pathExtension.lowercaseString isEqualToString:suffix];
}
template<size_t limit>inline NSData* readSmallFile(NSURL* url){
    if(!localFileURL(url)||!url.fileSystemRepresentation)return nil;
    int fd=open(url.fileSystemRepresentation,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return nil;
    struct stat st{};
    NSData* data=nil;
    if(!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_size>0&&st.st_size<=off_t(limit)){
        unsigned char buf[limit+1];
        const auto n=read(fd,buf,sizeof buf);
        if(n==st.st_size)data=[NSData dataWithBytes:buf length:NSUInteger(n)];
    }
    close(fd);
    return data;
}
inline NSUserDefaults* preferences(){
    // Command-line preview hosts must not change a user's preferences.
    static NSUserDefaults* prefs=NSBundle.mainBundle.bundleIdentifier.length?
        [[NSUserDefaults alloc] initWithSuiteName:@"com.ak1nan.rerandtool.appearance"]:nil;
    return prefs;
}
}
