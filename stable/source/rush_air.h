#pragma once
#include "rush_routes.h"
#include "rise_lift.h"

static inline unsigned roll_gate(RushStage s) {
    switch(s) {
    case RUSH_JUMPING_SLASH: return 9;
    case RUSH_FALLING_BASH: return 22;
    case RUSH_PLUNGING_THRUST: return 8;
    case RUSH_LATCH_AND_EJECT: return 24;
    default: return 0;
    }
}

static inline float turn_frames(RushStage s) {
    return s==RUSH_JUMPING_SLASH ? 10 : s==RUSH_FALLING_BASH ? 16 : 14;
}
static inline uint16_t turn_pose(uint16_t from, uint16_t to, float t) {
    if (t>=1) return to;
    if (t<=0) return from;
    int delta=(int16_t)(to-from);
    return (uint16_t)(from+(int)(delta*t*t*(3-2*t)));
}

/* Join the two lift clips without the original 16 cm step at sample 40.
 * Match incoming velocity, then ease into the crest at the original height. */
static inline float lift_pose(float f) {
    if (f<36) {
        unsigned k=(unsigned)f;
        return scaling_height[k]+(f-k)*(scaling_height[k+1]-scaling_height[k]);
    }
    if (f>=64) return scaling_height[46];
    float t=(f-36)/28;
    float d=scaling_height[46]-scaling_height[36];
    return scaling_height[46]-d*(1-t)*(1-t)*(1-t);
}

/* Smooth the initial vertical impulse without changing apex or descent. */
static inline float lift_clock(float t) {
    if(t>=6) return t;
    float u=t/6;
    return t*u*(2-u);
}

static inline float landing_clock(RushStage s,float t) {
    const float start=s==RUSH_JUMPING_SLASH ? 30 : s==RUSH_FALLING_BASH ? 42 : 39;
    if (t<=start) return t;
    float d=t-start;
    return t+d*d*(s==RUSH_PLUNGING_THRUST ? .010f : .014f);
}

static inline float landing_rate(RushStage s,float f) {
    /* Play through the strike. Shorten the low hold, ease back to ready. */
    if (s==RUSH_JUMPING_SLASH) return 1.0f;
    float a=s==RUSH_FALLING_BASH ? 53 : 5;
    float b=s==RUSH_FALLING_BASH ? 90 : 62;
    float peak=s==RUSH_FALLING_BASH ? 1.62f : 2.0f;
    float base=s==RUSH_FALLING_BASH ? 1.16f : 1.36f;
    float r=f<a ? 0 : f<a+10 ? (f-a)*.1f : f<=b ? 1 :
            f<b+16 ? (b+16-f)*.0625f : 0;
    return base+(peak-base)*r*r*(3-2*r);
}
