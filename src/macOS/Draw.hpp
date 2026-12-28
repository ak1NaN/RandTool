#pragma once
#import <AppKit/AppKit.h>
#include "Panel.hpp"

namespace sml::mac {
constexpr unsigned body=0xa8abb2,header=0xb7bac1,graph=0x20232b,light=0xb4b7c1,
    ink=0x191d23,yellow=0xffc24a,cyan=0x67e5f8,border=0x52565e,pale=0xd5d6d9;
constexpr NSRect waveBounds={{8,76},{464,108}},readoutBounds={{390,45},{74,28}},mapBounds={{13,42},{108,32}};
inline NSRect rect(Box b){return NSMakeRect(b.x,b.y,b.w,b.h);}
inline NSString* pct(double v,bool sign=false){
    bool whole=std::abs(v*100.-std::round(v*100.))<.049;
    NSString* prefix=(sign&&v>0.)?@"+":@"";
    return [NSString stringWithFormat:whole?@"%@%.0f%%":@"%@%.1f%%",prefix,100*v];
}
inline NSString* rateLabel(double hz){
    return [NSString stringWithFormat:hz>0&&hz<.1?@"%.3g Hz":@"%.2f Hz",hz];
}
inline NSString* shown(Id p,const Config& c){
    switch(p){
        case Rate:return rateLabel(c.rate);
        case Division:return @(divisions[c.division].label);
        case Depth:return pct(c.depth);
        case Offset:return pct(c.offset,true);
        case Phase:return pct(c.phase);
        case Skew:return pct(c.skew,true);
        case PulseWidth:return pct(c.pulse);
        case Jitter:return pct(c.jitter);
        case Smooth:return pct(c.smooth/.2);
        case Minimum:return pct(c.lo);
        case Maximum:return pct(c.hi);
        default:return @"";
    }
}
inline NSString* status(const Config& c,double bpm){
    if(!c.sync)return rateLabel(c.rate);
    char buffer[40];
    std::snprintf(buffer,sizeof buffer,"%.3f",bpm);
    auto n=std::strlen(buffer);
    while(n>1&&buffer[n-1]=='0')buffer[--n]=0;
    if(n&&buffer[n-1]=='.')buffer[--n]=0;
    return [NSString stringWithFormat:@"%s BPM  ·  %s",buffer,divisions[c.division].label];
}

// Owned by one attached view. Each repaint uses the host backing scale.
// Keep the vertex buffer out of the audio thread and off the call stack.
struct Canvas {
    std::array<CGPoint,2*Scope::capacity+4> points;
    struct Style {
        double size=0;unsigned color=0;bool bold=false;
        NSDictionary<NSAttributedStringKey,id>* attrs=nil;
    } styles[28]{};
    CGContextRef g=nullptr;
    NSDictionary<NSAttributedStringKey,id>* style(double size,unsigned color,bool bold){
        auto* slot=&styles[27];
        for(auto& s:styles){
            if(!s.attrs){slot=&s;break;}
            if(s.size==size&&s.color==color&&s.bold==bold)return s.attrs;
        }
        auto f=[NSFont systemFontOfSize:size weight:bold?NSFontWeightSemibold:NSFontWeightRegular];
        auto rgb=[NSColor colorWithSRGBRed:((color>>16)&255)/255. green:((color>>8)&255)/255. blue:(color&255)/255. alpha:1.];
        slot->size=size;slot->color=color;slot->bold=bold;
        slot->attrs=@{NSFontAttributeName:f,NSForegroundColorAttributeName:rgb};
        return slot->attrs;
    }
    void paint(unsigned c){CGContextSetRGBFillColor(g,((c>>16)&255)/255.,((c>>8)&255)/255.,(c&255)/255.,1.);}
    void pen(unsigned c,double w){
        CGContextSetRGBStrokeColor(g,((c>>16)&255)/255.,((c>>8)&255)/255.,(c&255)/255.,1.);
        CGContextSetLineWidth(g,w);
    }
    void box(CGRect r,unsigned rgb){paint(rgb);CGContextFillRect(g,r);}
    void frame(Box r,unsigned rgb,double thickness=1.){
        pen(rgb,thickness);
        CGContextStrokeRect(g,CGRectInset(rect(r),thickness*.5,thickness*.5));
    }
    void line(double x,double y,double x2,double y2,unsigned rgb,double w=1.){
        pen(rgb,w);CGContextBeginPath(g);CGContextMoveToPoint(g,x,y);CGContextAddLineToPoint(g,x2,y2);CGContextStrokePath(g);
    }
    void dot(double x,double y,double rad,unsigned rgb){
        paint(rgb);CGContextFillEllipseInRect(g,CGRectMake(x-rad,y-rad,2*rad,2*rad));
    }
    void label(NSString* text,Box b,double size,unsigned rgb,int alignment=0,bool bold=false){
        auto attrs=style(size,rgb,bold);
        NSSize t=[text sizeWithAttributes:attrs];
        // Decimal values, the four-digit ID and fractional tempos must all fit.
        if(t.width>b.w-2){
            attrs=style(std::max(10.,std::floor(size*(b.w-2)/t.width*2.)*.5),rgb,bold);
            t=[text sizeWithAttributes:attrs];
        }
        const CGFloat x=b.x+(alignment<0?2.:alignment>0?b.w-t.width-2.:(b.w-t.width)*.5);
        [text drawAtPoint:NSMakePoint(std::floor(x*2.)*.5,std::round(b.y+(b.h-t.height)*.5)) withAttributes:attrs];
    }
    void button(int index,NSString* name,bool selected=false,bool enabled=true){
        auto b=buttons[index];unsigned accent=index==MapButton?yellow:cyan;
        if(index<=RunButton){
            if(selected)box(rect(b),accent);
            else frame(b,enabled?accent:border,1.7);
            label(name,b,15,selected?graph:accent,0,true);return;
        }
        box(rect(b),selected?yellow:pale);frame(b,border);
        label(name,b,14,enabled?ink:border,0,true);
    }
    void knob(int i,const Values& values,const Config& c){
        Id p=display::control(i,c);auto r=display::dials[i];
        double x=r.x+r.w*.5,y=296.;
        double level=values[p],angle=(level-.5)*1.52*pi;
        label(i==0?@"Rate":i==1?@"Depth":@"Offset",{r.x,246,r.w,23},15,ink,0,true);
        auto arc=[&](double begin,double end,unsigned color){
            if(std::abs(begin-end)<1.e-6)return;
            pen(color,3.2);CGContextBeginPath(g);
            CGContextAddArc(g,x,y,22.5,(-1.26+begin*1.52)*pi,(-1.26+end*1.52)*pi,end<begin);
            CGContextStrokePath(g);
        };
        arc(0.,1.,ink);arc(p==Offset?.5:0.,level,cyan);
        line(x,y,x+18*std::sin(angle),y-18*std::cos(angle),ink,3.6);
        label(shown(p,c),{r.x,319,r.w,23},15,ink,0,true);
    }
    void waveform(const Runtime& r,const Config& c,int level){
        const bool live=level>=0;
        box(waveBounds,graph);line(9,130.5,471,130.5,0x62646b);
        const double hz=c.hz(r.lastBpm.load(),r.lastBar.load());
        size_t n=0;
        auto vertex=[&](double x,int value){
            if(n<points.size())points[n++]=CGPointMake(9.+462.*x,178.-96.*value/Scope::maximum);
        };
        if(live)r.scope.trace(uint64_t(r.clock.now()*1000),Scope::span(hz,c.wave),c.smooth>0.||!hardEdges(c.wave),vertex);
        else display::preview(c,hz,vertex);
        // The live dot and numeric display share the very same FL value.
        if(live&&n)points[0].y=178.-96.*level/65536.;
        if(n>=2){
            pen(c.bypassed?display::bypassGray:yellow,2.3);
            CGContextSetLineJoin(g,kCGLineJoinRound);CGContextBeginPath(g);
            CGContextAddLines(g,points.data(),n);CGContextStrokePath(g);
            CGContextSetLineJoin(g,kCGLineJoinMiter);
        }
        if(live&&n)dot(469,points[0].y,3,yellow);
    }
    void value(int v){
        box(readoutBounds,graph);
        label(v>=0?pct(v/65536.):@"—",{391,47,70,22},15,yellow,1,true);
    }
    void arrow(double x,double y){
        pen(yellow,1.65);CGContextBeginPath(g);CGContextMoveToPoint(g,x-4,y-2);
        CGContextAddLineToPoint(g,x,y+2);CGContextAddLineToPoint(g,x+4,y-2);CGContextStrokePath(g);
    }
    void mapState(bool confirm,Wave wave){
        box(mapBounds,graph);
        if(confirm){button(MapButton,@"Clear All",true);return;}
        frame(buttons[MapButton],yellow,1.7);
        label(@(waves[unsigned(wave)]),{19,45,78,26},15,yellow,0,true);
        arrow(104,58);
    }
    void modeControl(const Config& c){
        if(hasSeed(c.wave)){
            label(@"Seed",{17,187,51,23},14,light,-1);
            if(c.repeat)box(rect(repeatBox),yellow);
            else frame(repeatBox,0x858993,1.);
            label(@"Repeat",repeatBox,12.5,c.repeat?graph:pale,0,true);
            label([NSString stringWithFormat:@"%u",c.seed],buttons[Reseed],15,yellow,-1,true);
            pen(yellow,1.7);CGContextBeginPath(g);CGContextAddArc(g,100,222,6,20*pi/180.,312*pi/180.,false);CGContextStrokePath(g);
            line(104,217,100,217,yellow,1.5);line(104,217,104,213,yellow,1.5);
        }else if(c.wave==Wave::Sine){
            label(@"Alignment",{17,187,112,23},14,light,-1);
            const int which=phaseChoice(c.phase);
            label(which<0?@"Custom":@(phases[which]),buttons[Reseed],15,yellow,-1,true);arrow(104,222);
        }else{
            const bool square=c.wave==Wave::Square;
            label(square?@"Pulse Width":@"Shape",{17,187,118,23},14,light,-1);
            label(shown(square?PulseWidth:Skew,c),{17,209,61,23},14.5,yellow,-1,true);
            const double value=square?(c.pulse-.04)/.92:(c.skew+1.)*.5;
            double tip=85.+38.*value;
            line(85,221,123,221,border,2);line(square?85:104,221,tip,221,yellow,2);dot(tip,221,2.6,yellow);
        }
    }
    void full(const Runtime& r,const Values& v,const Config& c,bool pending){
        const int level=tracing(r)?r.displayValue.load():-1;
        box(CGRectMake(0,0,width,height),body);box(CGRectMake(0,0,width,33),header);line(0,32.5,480,32.5,border);
        dot(19,16,9,border);dot(19,16,7.5,c.bypassed?display::bypassGray:yellow);
        label(@"RAND Tool",{33,4,88,24},15,ink,-1,true);
        int lane=r.lane.load();
        label(lane<0?@"Auto":[NSString stringWithFormat:@"ID %02d",lane+1],{123,6,57,21},12.5,ink,0,true);
        label(status(c,r.lastBpm.load()),{198,4,270,24},12.75,0x353b43,1);
        box(CGRectMake(8,38,464,202),graph);
        mapState(pending,c.wave);
        bool requested=r.requested.load();
        button(RunButton,requested?@"Stop":@"Run",requested,!c.bypassed&&r.enabled.load());
        for(int j=0;j<2;j++){
            auto b=display::dials[6+j];
            label(j?@"Max":@"Min",{b.x+3,48,37,20},13.5,light,-1);
            label(shown(j?Maximum:Minimum,c),{b.x+32,48,58,20},13.5,cyan,1,true);
        }
        line(386.5,47,386.5,69,border);
        value(level);waveform(r,c,level);
        modeControl(c);
        for(int i:{4,5}){
            int x=display::dials[i].x+5;auto p=display::controls[i];
            label(i==4?@"Jitter":@"Smooth",{x,187,102,23},14,light,-1);
            label(shown(p,c),{x,209,60,23},14.5,yellow,-1,true);
            double tip=x+58.+v[p]*36.;
            line(x+58,221,x+94,221,border,2);line(x+58,221,tip,221,yellow,2);dot(tip,221,2.6,yellow);
        }
        for(int i=0;i<3;i++)knob(i,v,c);
        button(HzButton,@"Hz",!c.sync);button(SyncButton,@"Sync",c.sync);
        button(FastButton,@"×10",c.fast,!c.sync);
        label(@"Phase",{370,246,90,23},15,ink,0,true);
        Box phase={370,272,91,25};box(rect(phase),pale);frame(phase,border);
        label(shown(Phase,c),phase,14,ink);line(372,295,372+87*c.phase,295,ink,1.4);
        button(HoldButton,@"Hold",c.hold);
        button(Retrigger,@"R",false,(!c.sync||!c.evolving)&&!(c.repeat&&r.playing.load()));
        line(465,346,476,335,border,1.2);line(470,346,476,340,border,1.2);
    }
};
}
