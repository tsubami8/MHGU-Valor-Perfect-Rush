#ifdef NDEBUG
#undef NDEBUG
#endif
#include "rush_air.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    assert(!rush_air_window(1,2,200,75));
    assert(!rush_air_window(2,0,200,75));
    assert(!rush_air_window(2,2,0,75));
    assert(!rush_air_window(2,2,59,75));
    assert(!rush_air_window(2,2,100,64));
    assert(rush_air_window(2,2,60,65));
    for (unsigned button=1;button<=3;++button) {
        unsigned blocked=0;
        assert(!rush_air_edge(button,0,&blocked,false));
        assert(!rush_air_edge(button,button,&blocked,true));
        assert(!rush_air_edge(0,button,&blocked,true));
        assert(rush_air_edge(button,0,&blocked,true)==button);
    }
    unsigned blocked=RUSH_A;
    assert(rush_air_edge(RUSH_X_AND_A,RUSH_A,&blocked,true)==RUSH_X);
    puts("PASS airborne input, no held or mixed carryover");
    for (int i=1;i<=640;i++) {
        float prev=lift_pose((i-1)*.1f), now=lift_pose(i*.1f);
        assert(now>=prev-.0001f && now-prev<.81f);
        assert(lift_clock(i*.1f)>=lift_clock((i-1)*.1f));
    }
    assert(lift_pose(64)==scaling_height[46]);
    assert(lift_clock(6)==6);
    for(int start=0;start<65536;start+=4096) {
        for(int delta=-32768;delta<32768;delta+=256) {
            int prev=0;
            for(int i=0;i<=16;i++) {
                uint16_t v=turn_pose(start,start+delta,i/16.f);
                int val=(int16_t)(v-start);
                assert(delta>=0 ? val>=prev && val<=delta : val<=prev && val>=delta);
                prev=val;
            }
            assert(prev==delta);
        }
    }
    assert(turn_frames(RUSH_JUMPING_SLASH)<12 && turn_frames(RUSH_FALLING_BASH)<=16 && turn_frames(RUSH_PLUNGING_THRUST)<26);
    assert(roll_gate(RUSH_FALLING_BASH)==0 && roll_gate(RUSH_JUMPING_SLASH)==0 && roll_gate(RUSH_SCALING_SLASH)==0);
    for (RushStage stage=RUSH_JUMPING_SLASH; stage<=RUSH_PLUNGING_THRUST; stage++) {
        float prev=0;
        float first=stage==RUSH_JUMPING_SLASH?12:stage==RUSH_FALLING_BASH?16:26;
        for(int i=1;i<=640;i++) {
            float t=i*.1f, u=landing_clock(stage,t);
            assert(u>prev && u-prev<.21f);
            if(t<=first) assert(t==u);
            prev=u;
        }
        for(int i=0;i<=128;i++) {
            float rate=landing_rate(stage,(float)i);
            assert(rate>=1 && rate<=2);
        }
    }
    assert(landing_clock(RUSH_PLUNGING_THRUST,48)<55);
    puts("PASS monotone descent, first-hit timings, plunge clearance and landing rates");
    puts("PASS lift, crest, shortest turns, attack timing, landing gates");
}
