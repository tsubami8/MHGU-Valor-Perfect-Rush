#include "rush_timing.h"

#include <stddef.h>

enum { RISE_BUFFER = 10 };

const RushGroundTiming *rush_ground_timing(RushStage stage)
{
    static const RushGroundTiming ground[] = {
        [RUSH_ENTRY_SLASH] = {144, 90, 100, 130, 95, {{52, 12}}},
        [RUSH_FIRST] = {140, 80, 90, 120, 85, {{10, 6}, {24, 11}, {48, 11}}},
        [RUSH_SECOND] = {100, 40, 50, 80, 45, {{14, 6}}},
        [RUSH_THRUST] = {RUSH_THRUST_RECOVERY, 0, 0, 0, 0, {{26, 10}}},
    };
    if (stage < RUSH_ENTRY_SLASH || stage > RUSH_THRUST)
        return NULL;
    return &ground[stage];
}

RushWindow rush_ground_press(RushStage stage, float frame, float *execute_at)
{
    *execute_at = -1;
    const RushGroundTiming *timing = rush_ground_timing(stage);
    if (!timing || !timing->timed_open || frame >= timing->timed_end)
        return RUSH_WINDOW_CLOSED;
    if (frame >= timing->timed_open - RISE_BUFFER) {
        *execute_at = timing->timed_open;
        return frame >= *execute_at ? RUSH_WINDOW_TIMED : RUSH_WINDOW_CLOSED;
    }
    if (frame >= timing->weak_open - RISE_BUFFER) {
        *execute_at = timing->weak_open;
        return frame >= *execute_at ? RUSH_WINDOW_EARLY : RUSH_WINDOW_CLOSED;
    }
    return RUSH_WINDOW_CLOSED;
}
