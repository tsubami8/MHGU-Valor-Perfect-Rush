#ifndef VALOR_RUSH_TIMING_H
#define VALOR_RUSH_TIMING_H

#include "rush_routes.h"

typedef struct {
    uint16_t first_frame;
    uint16_t frames;
} RushHitWindow;

typedef struct {
    uint8_t attack_end;
    uint8_t weak_open;
    uint8_t timed_open;
    uint8_t timed_end;
    uint8_t cue;
    RushHitWindow hits[3];
} RushGroundTiming;

const RushGroundTiming *rush_ground_timing(RushStage stage);

enum {
    RUSH_GU_THRUST_RELEASE = 55,
    RUSH_THRUST_RECOVERY = 74,
    RUSH_LEGACY_THRUST_WINDOW = 30
};

/* Late inputs never advance the combo. A return value of CLOSED with a valid
 * execute_at means a legal input is waiting for its command window to open. */
RushWindow rush_ground_press(RushStage stage, float frame, float *execute_at);

#endif
