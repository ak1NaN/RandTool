#pragma once
#import <AppKit/AppKit.h>
#include "Panel.hpp"
#include "Skin.hpp"
#include "Fonts.hpp"

namespace sml::mac {
constexpr NSRect waveBounds={{12,86},{504,120}},mapBounds={{16,208},{117,56}};
// Keep a uniform margin around each region. AppKit rounds damage out
// to whole backing pixels, up to two canvas units at 100% on a 1x screen.
constexpr NSRect dialBounds[]={{{16,272},{109,100}},{{200,272},{95,100}},{{295,272},{95,100}}};
constexpr CGFloat bleed=2.05;
inline bool inside(NSRect part,NSRect region){
    return NSContainsRect(NSInsetRect(region,-bleed,-bleed),part);
}
inline unsigned changedDials(const Values& previous,const Values& current){
    unsigned mask=0;
    for(unsigned i=0;i<Count;++i){
        if(previous[i]==current[i])continue;
        switch(i){
            case Rate:case Division:mask|=1;break;
            case Depth:mask|=2;break;
            case Offset:mask|=4;break;
            default:return 0;
        }
    }
    return mask;
}
inline NSRect rect(Box b){return NSMakeRect(b.x,b.y,b.w,b.h);}
inline NSString* pct(double v,bool sign=false){
    bool whole=std::abs(v*100.-std::round(v*100.))<.049;
    NSString* prefix=(sign&&v>0.)?@"+":@"";
    return [NSString stringWithFormat:whole?@"%@%.0f %%":@"%@%.1f %%",prefix,100*v];
}
inline NSString* rateLabel(double hz){
    return [NSString stringWithFormat:hz>=9.995?@"%.1f Hz":@"%.2f Hz",hz];
}
inline NSString* shown(Id p,const Config& c){
    switch(p){
        case Rate:return rateLabel(c.fast?c.rate*.1:c.rate);
        case Division:return @(divisions[c.division].label);
        case Depth:return [NSString stringWithFormat:c.depth>=.9995?@"%.0f %%":@"%.1f %%",c.depth*100.];
        case Offset:return pct(c.offset);
        case Phase:return pct(c.phase);
        case WaveShape:return [NSString stringWithFormat:@"%.0f %%",std::round(c.bend*100.)];
        case Steps:return c.steps?[NSString stringWithFormat:@"%d",c.steps]:@"Off";
        case Skew:return pct(c.skew,true);
        case PulseWidth:return pct(c.pulse);
        case Jitter:return pct(c.jitter);
        case Smooth:return pct(c.smooth/.2);
        case Minimum:return pct(c.lo);
        case Maximum:return pct(c.hi);
        default:return @"";
    }
}
// One cache per attached panel. No drawing, font or skin work on a tick.
struct Canvas {
    std::array<CGPoint,256> points;
    struct Style {
        Color tint=0;bool strong=false;
        NSDictionary<NSAttributedStringKey,id>* attrs=nil;
    } styles[16]{};
    CGContextRef g=nullptr;
    Palette t=dark;
    bool enabled=true;
    int pressed=-1,dragging=-1;
    void changePalette(const Palette& palette){
        t=palette;
        for(auto& s:styles)s.attrs=nil;
    }
    NSDictionary<NSAttributedStringKey,id>* style(Color color,bool strong){
        auto* slot=&styles[15];
        for(auto& s:styles){
            if(!s.attrs){slot=&s;break;}
            if(s.tint==color&&s.strong==strong)return s.attrs;
        }
        auto font=panelFont(strong);
        slot->strong=strong;slot->tint=color;
        slot->attrs=@{NSFontAttributeName:font,NSForegroundColorAttributeName:rgb(color),
                      NSKernAttributeName:@(strong?reui::strongSpacing:reui::regularSpacing)};
        return slot->attrs;
    }
    void paint(Color c){CGContextSetRGBFillColor(g,((c>>16)&255)/255.,((c>>8)&255)/255.,(c&255)/255.,1.);}
    void pen(Color c,double w,bool round=false){
        CGContextSetRGBStrokeColor(g,((c>>16)&255)/255.,((c>>8)&255)/255.,(c&255)/255.,1.);
        CGContextSetLineCap(g,round?kCGLineCapRound:kCGLineCapButt);
        CGContextSetLineWidth(g,w);
    }
    void box(CGRect area,Color rgb){paint(rgb);CGContextFillRect(g,area);}
    void rounded(Box b,Color c,double radius=4){
        auto path=CGPathCreateWithRoundedRect(rect(b),radius,radius,nullptr);
        paint(c);CGContextAddPath(g,path);CGContextFillPath(g);CGPathRelease(path);
    }
    void line(double x,double y,double x2,double y2,Color rgb,double w=2.,bool round=false){
        pen(rgb,w,round);CGContextBeginPath(g);CGContextMoveToPoint(g,x,y);CGContextAddLineToPoint(g,x2,y2);CGContextStrokePath(g);
    }
    void dot(double x,double y,double rad,Color c){
        paint(c);CGContextFillEllipseInRect(g,CGRectMake(x-rad,y-rad,2*rad,2*rad));
    }
    void tri(double x,double y,double w,double h,Color c){
        paint(c);CGContextBeginPath(g);CGContextMoveToPoint(g,x-w/2,y);CGContextAddLineToPoint(g,x+w/2,y);
        CGContextAddLineToPoint(g,x,y+h);CGContextClosePath(g);CGContextFillPath(g);
    }
    void label(NSString* text,double x,double y,Color color,int align=-1,double maxWidth=0,bool strong=false){
        auto attrs=style(color,strong);
        const NSSize size=[text sizeWithAttributes:attrs];
        const double fit=maxWidth>0&&size.width>maxWidth?maxWidth/size.width:1.;
        CGContextSaveGState(g);
        CGContextTranslateCTM(g,x-(align<0?0.:align>0?1.:.5)*size.width*fit,y-size.height/2.-.3);
        CGContextScaleCTM(g,fit,1.);
        [text drawAtPoint:NSZeroPoint withAttributes:attrs];
        CGContextRestoreGState(g);
    }
    Color warm()const{return enabled?t.orange:t.off;}
    Color cold()const{return enabled?t.cyan:t.off;}
    // Short, neutral corners are local to the control being adjusted.
    // No persistent selection color on the title or on the panel.
    void corners(Box b,Color ink){
        for(int i:{-1,1})for(int j:{-1,1}){
            const double x=b.x+(i>0?b.w:0),y=b.y+(j>0?b.h:0);
            line(x-i*5,y,x,y,ink,1.6);line(x,y,x,y-j*5,ink,1.6);
        }
    }
    void gesture(const Config& c){
        if(dragging>=0){
            if(dragging<3){
                const auto d=display::dials[dragging];
                const int w=dragging==0?90:dragging==1?86:68;
                corners({d.x+d.w/2-w/2,274,w,96},t.text);
            }else if(dragging==3){
                const auto field=CGRectInset(rect(display::phaseField),-1,-1);
                pen(t.text,2.);CGContextStrokeRect(g,field);
            }
            else if(dragging<display::dialCount){
                auto d=display::dials[dragging];
                if(dragging==6||dragging==7)corners({d.x+1,53,d.w-2,28},t.caption);
                else corners({d.x+3,236,dragging==9?48:62,26},warm());
            }else corners({426,53,84,28},t.caption);
        }else if(pressed==repeatButton)corners(repeatBox,t.caption);
        else if(pressed==Reseed){
            if(hasSeed(c.wave))corners(seedArrow,t.caption);
            else corners({410,53,99,28},t.caption);
        }else if(pressed==MapButton)corners({17,236,111,26},t.caption);
        else if(pressed==PowerButton)corners({8,6,30,30},t.text);
        else if(pressed==FastButton)corners({126,347,24,24},t.text);
        else if(pressed>=RunButton&&pressed<=HoldButton)
            corners(buttons[pressed],pressed==RunButton?t.caption:t.text);
    }
    void button(Box b,NSString* name,bool selected,bool available=true){
        const bool active=enabled&&available;
        box(rect(b),t.edge);box(CGRectInset(rect(b),2,2),selected?(active?t.accent:t.off):t.field);
        label(name,b.x+b.w*.5,b.y+b.h*.5,selected?t.ink:active?t.text:t.off,0,b.w-7);
    }
    void arc(double x,double y,double radius,double a,double b,Color ink,double thickness=4){
        if(b<=a+.0001)return;
        pen(ink,thickness);CGContextBeginPath(g);
        CGContextAddArc(g,x,y,radius,a,b,false);CGContextStrokePath(g);
    }
    void knob(int index,const Values& v,const Config& c){
        constexpr double y=325;
        NSString* labels[]={@"Rate",@"Depth",@"Offset",@"Phase"};
        const auto b=display::dials[index];
        const double x=b.x+b.w*.5;
        const Id id=display::control(index,c);
        label(labels[index],x,285,t.text,0,b.w-2);
        label(shown(id,c),x,y+34,t.text,0,b.w-2);
        constexpr double top=-pi*.5,span=150*pi/180.;
        const double angle=top+(2.*v[id]-1.)*span;
        const Color fill=enabled?t.cyan:t.off,base=enabled?t.ink:t.divider;
        if(id==Offset){
            if(angle>top){
                arc(x,y,24,top-span,top,base,4.6);
                arc(x,y,24,top,angle-.08,fill,4.6);
                arc(x,y,24,angle+.08,top+span,base,4.6);
            }else{
                arc(x,y,24,top-span,angle-.08,base,4.6);
                arc(x,y,24,angle+.08,top,fill,4.6);
                arc(x,y,24,top,top+span,base,4.6);
            }

        }else{
            arc(x,y,24,top-span,angle-.08,fill,4.6);arc(x,y,24,angle+.08,top+span,base,4.6);
        }
        line(x,y,x+24*std::cos(angle),y+24*std::sin(angle),base,4.7,true);
    }
    void title(const Runtime& r,const Config& c){
        box(CGRectMake(0,0,width,height),t.outside);
        rounded({4,4,520,376},t.body,6);
        CGContextSaveGState(g);CGContextClipToRect(g,CGRectMake(4,4,520,34));
        rounded({4,4,520,55},t.title,6);CGContextRestoreGState(g);
        dot(23,21,13,t.edge);dot(23,21,11,c.bypassed?0x888888:0xffc000);
        label(@"RE RAND Tool",44,21,t.text,-1,148,true);
        const int lane=r.lane.load();
        label(lane<0?@"Auto":[NSString stringWithFormat:@"ID %02d",lane+1],202,21,t.text,-1,82);
        for(double x:{440.,472.,504.}){dot(x,21,13,t.edge);dot(x,21,11,t.body);}
        arc(440,21,6,-.12,1.76,t.text,2.);arc(440,21,6,pi-.12,pi+1.76,t.text,2.);
        tri(434,20,6,4.7,t.text);tri(446,22,6,-4.7,t.text);
        box(CGRectMake(465,14,14,14),t.text);box(CGRectMake(468,15,8,5),t.body);
        for(double x:{497.,504.,511.})dot(x,21,1.9,t.text);
    }
    void waveform(const Runtime& r,const Config& c,bool partial=false){
        const bool live=tracing(r);
        // Restore the border under the fractional left and right pixels.
        // Repeated translucent edge draws would otherwise build a dark seam.
        if(partial){
            const CGRect borders[]={
                CGRectMake(NSMinX(waveBounds)-bleed,NSMinY(waveBounds)-bleed,2*bleed,NSHeight(waveBounds)+2*bleed),
                CGRectMake(NSMaxX(waveBounds)-bleed,NSMinY(waveBounds)-bleed,2*bleed,NSHeight(waveBounds)+2*bleed)};
            paint(t.body);CGContextFillRects(g,borders,2);
        }
        box(NSInsetRect(waveBounds,0.,partial?-bleed:0.),t.screen);
        line(12,146,516,146,0x5b5b5b,1.6);
        const double hz=c.hz(r.lastBpm.load(),r.lastBar.load());
        CGContextSaveGState(g);CGContextClipToRect(g,waveBounds);
        pen(warm(),3.,true);CGContextSetLineJoin(g,kCGLineJoinRound);
        CGContextBeginPath(g);
        size_t n=0;
        auto vertex=[&](double x,int value){
            if(n==points.size()){
                CGContextAddLines(g,points.data(),n);
                points[0]=points[n-1];n=1;
            }
            const double y=double(value)/Scope::maximum;
            points[n++]=CGPointMake(12.+504.*x,199.-106.*y);
        };
        auto finish=[&](){
            if(n>=2)CGContextAddLines(g,points.data(),n);
            CGContextStrokePath(g);CGContextBeginPath(g);n=0;
        };
        auto band=[&](double left,double right,int low,int high){
            finish();
            if(right>left)box(CGRectMake(12.+504.*left,197.5-106.*high/255.,
                                 504.*(right-left),3.+106.*(high-low)/255.),warm());
        };
        if(live)r.scope.trace(uint64_t(r.clock.now()*1000),Scope::seconds,true,vertex,band);
        else if(Scope::dense(c,hz)){
            const int code=Scope::envelope(c);
            if(code&Scope::bandFlag)band(0.,1.,(code>>8)&255,code&255);
            else{vertex(0.,code);vertex(1.,code);}
        }else display::preview(c,hz,vertex);
        finish();
        CGContextRestoreGState(g);
    }
    void mapState(bool confirm,Wave wave){
        box(mapBounds,t.screen);
        label(@"Waveform",20,221,t.caption,-1,88);
        if(confirm){
            box(CGRectMake(19,236,107,26),t.accent);label(@"Clear All",72,249,t.ink,0,102);
        }else{
            label(@(waves[unsigned(wave)]),20,249,warm(),-1,81);tri(112,244,14,10,warm());
        }
    }
    void modeControl(const Config& c){
        if(hasSeed(c.wave)){
            label(@"Seed",295,67,t.caption,-1,40);
            label([NSString stringWithFormat:@"%u",c.seed],341,67,warm(),-1,59);
            arc(415,67,8,.33,5.55,warm(),2.3);tri(421,57,9,8,warm());
            box(rect(repeatBox),c.repeat?(enabled?t.accent:t.off):t.outline);
            label(@"Repeat",471,67,c.repeat?t.ink:t.caption,0,70);
        }else if(c.wave!=Wave::Sine){
            const bool square=c.wave==Wave::Square;
            label(square?@"Pulse Width":@"Skew",305,67,t.caption,-1,120);
            label(shown(square?PulseWidth:Skew,c),505,67,cold(),1,78);
        }
    }
    void syncMode(const Config& c){
        const auto beat=buttons[SyncButton];
        button(buttons[HzButton],@"Hz",!c.sync);
        button(beat,@"",c.sync);
        const Color ink=c.sync?t.ink:enabled?t.text:t.off;
        // Metronome, with an angled pendulum instead of the word "Sync".
        line(145,320,141,333,ink,2.2,true);line(141,333,156,333,ink,2.2,true);
        line(156,333,154,326,ink,2.2,true);line(148,328,153,317,ink,2.4,true);
        line(105,311,119,311,t.divider,1.5);
        box(CGRectMake(129,350,18,18),t.edge);
        box(CGRectMake(131,352,14,14),c.fast?(enabled?t.accent:t.off):t.field);
        label(@"×10",151,359,c.sync?t.off:t.text,-1,38);
    }
    void phase(const Runtime& r,const Config& c){
        label(@"Phase",452,291,t.text,0,86);
        const auto field=rect(display::phaseField);
        box(field,t.edge);box(CGRectInset(field,2,2),t.field);
        // The triangle marks an edited phase. Its size does not encode
        // phase or fill the number box. The numeric readout stays legible.
        label(shown(Phase,c),447,317,t.text,0,57);
        paint(c.phase>0.&&enabled?t.cyan:t.body);
        CGContextBeginPath(g);CGContextMoveToPoint(g,493,308);
        CGContextAddLineToPoint(g,477,317);CGContextAddLineToPoint(g,493,326);
        CGContextClosePath(g);CGContextFillPath(g);
        button(buttons[HoldButton],@"Hold",c.hold);
        const bool active=enabled&&(!c.sync||!c.evolving)&&!(c.repeat&&r.playing.load());
        const bool retrigger=active&&pressed==Retrigger;
        dot(482,349,13,t.edge);dot(482,349,11,retrigger?t.accent:t.field);
        label(@"R",482,349,retrigger?t.ink:active?t.text:t.off,0,18);
    }
    void rangeField(int index,double value){
        // Left-align both values after the measured label. Keep the gap to
        // the unit constant even for narrow digits and fractional values.
        const double left=display::dials[index].x+4;
        NSString* caption=index==6?@"Min":@"Max";
        const double titleWidth=std::min(index==6?33.:38.,[caption sizeWithAttributes:style(t.caption,false)].width);
        const double numberX=left+titleWidth+6;
        const double scaled=100.*value;
        NSString* digits=[NSString stringWithFormat:std::abs(scaled-std::round(scaled))<.05?@"%.0f":@"%.1f",scaled];
        const double numberWidth=std::min(36.,[digits sizeWithAttributes:style(cold(),false)].width);
        label(caption,left,67,t.caption,-1,titleWidth);
        label(digits,numberX,67,cold(),-1,numberWidth);
        label(@"%",numberX+numberWidth+4,67,cold(),-1,18);
    }
    void full(const Runtime& r,const Values& v,const Config& c,bool pending){
        title(r,c);
        rounded({12,46,504,222},t.screen);
        const bool running=r.requested.load();
        const auto run=rect(buttons[RunButton]);
        const auto color=enabled&&r.enabled.load()?warm():t.off;
        box(run,color);if(!running)box(CGRectInset(run,2,2),t.screen);
        label(running?@"Stop":@"Run",48.5,67,running?t.ink:color,0,51);
        rangeField(6,c.lo);rangeField(7,c.hi);
        modeControl(c);waveform(r,c);
        mapState(pending,c.wave);
        for(int i:{8,9,4,5}){
            const Id p=display::controls[i];
            const int x=display::dials[i].x+7;
            const bool available=display::editable(p,c.wave);
            label(@(specs[p].name),x,221,t.caption,-1,i==8?52:i==9?48:86);
            label(shown(p,c),x,249,available?warm():t.caption,-1,85);
        }
        for(int i=0;i<3;i++)knob(i,v,c);
        syncMode(c);phase(r,c);
        gesture(c);
    }
};
}
