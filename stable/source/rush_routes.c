#include "rush_routes.h"

#include <stddef.h>

static bool enter(RushState *state, RushStage stage, bool timed)
{
    *state = (RushState){
        .stage = stage, .profile = state->profile, .branches = state->branches, .imported = state->imported, .timed = timed
    };
    return true;
}

void rush_start(RushState *state, RushProfile profile, RushBranches branches)
{
    *state = (RushState){.stage = RUSH_ENTRY_SLASH, .profile = profile, .branches = branches};
}

bool rush_update(RushState *state, RushEvent event)
{
    if (state->stage == RUSH_INACTIVE) return false;
    if (event.interrupted) return enter(state, RUSH_INACTIVE, false);

    if (state->stage == RUSH_THRUST && event.thrust_hit_confirmed)
        state->thrust_hit = true;

    if (event.window != RUSH_WINDOW_CLOSED) {
        const bool timed = event.window == RUSH_WINDOW_TIMED;
        switch (state->stage) {
        case RUSH_ENTRY_SLASH:
        case RUSH_FIRST:
        case RUSH_SECOND:
            if (event.pressed == RUSH_X)
                return enter(state, (RushStage)(state->stage + 1), timed);
            break;
        case RUSH_THRUST:
            if (!state->thrust_hit)
                break;
            if (event.pressed == RUSH_A && state->branches.a != RUSH_BRANCH_NONE)
                return enter(state, state->branches.a == RUSH_BRANCH_GU ?
                             RUSH_GU_TRUE_ROUNDSLASH : RUSH_SCALING_SLASH, false);
            if (event.pressed == RUSH_X && state->branches.x != RUSH_BRANCH_NONE)
                return enter(state, state->branches.x == RUSH_BRANCH_GU ?
                             RUSH_GU_JUMPING_DOUBLE_SLASH : RUSH_LATCH_AND_EJECT, state->timed);
            break;
        case RUSH_SCALING_SLASH:
            switch (event.pressed) {
            case RUSH_X_AND_A: return enter(state, RUSH_PLUNGING_THRUST, false);
            case RUSH_X:       return enter(state, RUSH_JUMPING_SLASH, false);
            case RUSH_A:       return enter(state, RUSH_FALLING_BASH, false);
            default: break;
            }
            break;
        default: break;
        }
    }
    if (event.finished) return enter(state, RUSH_INACTIVE, false);
    return false;
}

const RushHit *rush_hits(RushState state, uint8_t *count)
{
    /* GU uses the nearest integer to two thirds of the Sunbreak value for each hit. */
#define HIT(iceborne, sunbreak, stun, blunt) \
    {{[RUSH_ICEBORNE] = iceborne, [RUSH_SUNBREAK] = sunbreak, [RUSH_GU] = (2 * (sunbreak) + 1) / 3}, stun, blunt}
#define SHARED_HIT(mv, stun, blunt) HIT(mv, mv, stun, blunt)
    static const RushHit entry[] = {HIT(30, 40, 0, false)};
    static const RushHit first[] = {HIT(25, 10, 10, true), HIT(23, 15, 0, false), HIT(30, 15, 0, false)};
    static const RushHit first_timed[] = {HIT(45, 30, 10, true), HIT(45, 35, 0, false), HIT(60, 30, 0, false)};
    static const RushHit second[] = {HIT(35, 20, 30, true)};
    static const RushHit second_timed[] = {HIT(55, 50, 30, true)};
    static const RushHit thrust[] = {HIT(45, 30, 0, false)};
    static const RushHit thrust_timed[] = {HIT(65, 70, 0, false)};
    if (state.imported) {
        *count = 1;
        static const RushHit scaling[] = {SHARED_HIT(14, 0, false)};
        static const RushHit jumping[] = {SHARED_HIT(14, 0, false)};
        static const RushHit bash[] = {SHARED_HIT(52, 30, true), SHARED_HIT(47, 30, true)};
        static const RushHit plunging[] = {SHARED_HIT(24, 0, false), SHARED_HIT(14, 0, false), SHARED_HIT(14, 0, false)};
        switch (state.stage) {
        case RUSH_SCALING_SLASH: return scaling;
        case RUSH_JUMPING_SLASH: return jumping;
        case RUSH_FALLING_BASH: *count = 2; return bash;
        case RUSH_PLUNGING_THRUST: *count = 3; return plunging;
        default: break;
        }
    }
    static const RushHit scaling[] = {SHARED_HIT(10, 0, true), SHARED_HIT(20, 0, true)};
    static const RushHit jumping[] = {SHARED_HIT(15, 0, false)};
    static const RushHit bash[] = {SHARED_HIT(69, 60, true)};
    static const RushHit plunging[] = {SHARED_HIT(30, 0, false), SHARED_HIT(30, 0, false), SHARED_HIT(30, 0, false)};
    static const RushHit eject[] = {SHARED_HIT(45, 0, false)};
    static const RushHit eject_timed[] = {SHARED_HIT(70, 0, false)};
#undef SHARED_HIT
#undef HIT

    *count = 1;
    switch (state.stage) {
    case RUSH_ENTRY_SLASH: return entry;
    case RUSH_FIRST: *count = 3; return state.timed ? first_timed : first;
    case RUSH_SECOND: return state.timed ? second_timed : second;
    case RUSH_THRUST: return state.timed ? thrust_timed : thrust;
    case RUSH_SCALING_SLASH: *count = 2; return scaling;
    case RUSH_JUMPING_SLASH: return jumping;
    case RUSH_FALLING_BASH: return bash;
    case RUSH_PLUNGING_THRUST: *count = 3; return plunging;
    case RUSH_LATCH_AND_EJECT: return state.timed ? eject_timed : eject;
    default: *count = 0; return NULL;
    }
}

int rush_mount_points(RushStage stage)
{
    if (stage==RUSH_JUMPING_SLASH) return 30;
    if (stage==RUSH_FALLING_BASH || stage==RUSH_PLUNGING_THRUST) return 0;
    return -1; /* pass through */
}

RushMountRatio rush_mount_ratio(RushStage stage)
{
    switch (stage) {
    case RUSH_JUMPING_SLASH:   return (RushMountRatio){2, 3};
    case RUSH_FALLING_BASH:    return (RushMountRatio){1, 3};
    case RUSH_PLUNGING_THRUST: return (RushMountRatio){1, 2};
    default:                  return (RushMountRatio){0, 1};
    }
}
