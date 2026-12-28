#pragma once
#include <algorithm>
#include <cmath>
namespace run {
// NewTick is FL's native opportunity to publish a controller value. Do not
// apply the old MIDI half-buffer lead. Here we see the *mixing* position,
// not a wall clock callback or the physical time of speaker playback.
struct SyncClock {
    // At NewTick a backwards transition starts the next pass. The span
    // includes the last tick before wrap. Rounding in ticks avoids treating
    // a one-sample residue as a whole extra musical period.
    static double wrapLength(double prior,double current,double ppq)noexcept{
        if(!(ppq>0.)||!(prior>current))return 0.;
        double back=(prior-current)*ppq;
        if(!(back>.5)||!std::isfinite(back))return 0.;
        return (std::round(back)+1.)/ppq;
    }
    static double tickPosition(double hostBeat,double ppq,double samplesPerTick)noexcept{
        const double ticks=hostBeat*ppq;
        // Integer audio sample positions can straddle a mathematical tick.
        // Snap only near an integer, leaving a real sub-tick phase intact.
        const double nearest=std::round(ticks);
        const double epsilon=std::min(.125,1.1/std::max(1.,samplesPerTick));
        return std::abs(ticks-nearest)<=epsilon?nearest:ticks;
    }
    static double songBeat(double beat,double ppq,double spt)noexcept{
        if(!std::isfinite(beat)||beat<=0.||beat>1.e10)return 0.;
        return tickPosition(beat,ppq,spt)/ppq;
    }
    static double songSeconds(double ms,double beat,double bpm)noexcept{
        // Use FL's timeline in milliseconds even through tempo changes.
        // Ignore an unavailable coordinate, and remove sub-nanosecond noise.
        const double byBeat=beat*60./bpm;
        if(!std::isfinite(ms)||ms<=0.||ms>1.e13)return byBeat;
        const double seconds=.001*ms;
        if(std::abs(seconds-byBeat)<1.e-9)return byBeat;
        return std::round(ms*1.e6)/1.e9;
    }
    static double position(double hostBeat,double ppq,double samplesPerTick,bool hard)noexcept{
        if(!std::isfinite(hostBeat) || std::abs(hostBeat)>1.e10)return 0.;
        if(!(ppq>0&&ppq<=32768))return hostBeat;
        const double t=tickPosition(hostBeat,ppq,samplesPerTick);
        // A hard boundary belongs to the closest available tick. In a tie
        // prefer the earlier tick. This offset is used for deciding WHICH
        // draw is due; no audio samples are read, delayed or moved.
        // Smooth integrates real elapsed time up to this exact position.
        return (t+(hard?.5:0.)+1.e-8)/ppq;
    }
};
}
