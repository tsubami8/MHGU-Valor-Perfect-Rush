#include "rush_routes.h"

#include <stddef.h>

static bool enter(RushState *state, RushStage stage, bool timed)
{
    *state = (RushState){.stage = stage, .profile = state->profile, .timed = timed};
    return true;
}

void rush_start(RushState *state, RushProfile profile)
{
    *state = (RushState){.stage = RUSH_ENTRY_SLASH, .profile = profile};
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
            if (state->thrust_hit && event.pressed == RUSH_A)
                return enter(state, RUSH_SCALING_SLASH, false);
            if (state->thrust_hit && event.pressed == RUSH_X)
                return enter(state, RUSH_LATCH_AND_EJECT, state->timed);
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
    /* {Iceborne, Sunbreak}. Sunbreak ShortSword.rcol.20 rows 38–43 and 46–50. */
    static const RushHit entry[] = {{{30, 40}, 0, false}};
    static const RushHit first[] = {{{25, 10}, 10, true}, {{23, 15}, 0, false}, {{30, 15}, 0, false}};
    static const RushHit first_timed[] = {{{45, 30}, 10, true}, {{45, 35}, 0, false}, {{60, 30}, 0, false}};
    static const RushHit second[] = {{{35, 20}, 30, true}};
    static const RushHit second_timed[] = {{{55, 50}, 30, true}};
    static const RushHit thrust[] = {{{45, 30}, 0, false}};
    static const RushHit thrust_timed[] = {{{65, 70}, 0, false}};
#define FIXED_HIT(mv, stun, blunt) {{mv, mv}, stun, blunt}
    static const RushHit scaling[] = {FIXED_HIT(14, 0, false)};
    static const RushHit jumping[] = {FIXED_HIT(14, 0, false)};
    static const RushHit bash[] = {FIXED_HIT(52, 30, true), FIXED_HIT(47, 30, true)};
    static const RushHit plunging[] = {FIXED_HIT(24, 0, false), FIXED_HIT(14, 0, false), FIXED_HIT(14, 0, false)};
    static const RushHit eject[] = {FIXED_HIT(45, 0, false)};
    static const RushHit eject_timed[] = {FIXED_HIT(70, 0, false)};
#undef FIXED_HIT

    *count = 1;
    switch (state.stage) {
    case RUSH_ENTRY_SLASH: return entry;
    case RUSH_FIRST: *count = 3; return state.timed ? first_timed : first;
    case RUSH_SECOND: return state.timed ? second_timed : second;
    case RUSH_THRUST: return state.timed ? thrust_timed : thrust;
    case RUSH_SCALING_SLASH: return scaling;
    case RUSH_JUMPING_SLASH: return jumping;
    case RUSH_FALLING_BASH: *count = 2; return bash;
    case RUSH_PLUNGING_THRUST: *count = 3; return plunging;
    case RUSH_LATCH_AND_EJECT: return state.timed ? eject_timed : eject;
    default: *count = 0; return NULL;
    }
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
