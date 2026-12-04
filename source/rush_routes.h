#ifndef VALOR_RUSH_ROUTES_H
#define VALOR_RUSH_ROUTES_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    RUSH_INACTIVE,
    RUSH_ENTRY_SLASH,
    RUSH_FIRST,
    RUSH_SECOND,
    RUSH_THRUST,
    RUSH_SCALING_SLASH,
    RUSH_JUMPING_SLASH,
    RUSH_FALLING_BASH,
    RUSH_PLUNGING_THRUST,
    RUSH_LATCH_AND_EJECT
} RushStage;

typedef enum {
    RUSH_ICEBORNE,
    RUSH_SUNBREAK
} RushProfile;

typedef enum {
    RUSH_NO_INPUT,
    RUSH_X,
    RUSH_A,
    RUSH_X_AND_A
} RushInput;

typedef enum {
    RUSH_WINDOW_CLOSED,
    RUSH_WINDOW_EARLY,
    RUSH_WINDOW_TIMED
} RushWindow;

typedef struct {
    RushStage stage;
    RushProfile profile;
    bool timed;
    bool thrust_hit;
} RushState;

typedef struct {
    RushInput pressed;
    RushWindow window;
    bool thrust_hit_confirmed;
    bool finished;
    bool interrupted;
} RushEvent;

typedef struct {
    uint8_t motion_value[2]; /* Indexed by RushProfile. */
    uint8_t stun;
    bool blunt;
} RushHit;

typedef struct {
    uint8_t numerator;
    uint8_t denominator;
} RushMountRatio;

/* Called after MHGU accepts the native X command in Valor return-hop table 57. */
void rush_start(RushState *state, RushProfile profile);
/* The engine supplies animation windows, press edges and real collision events. */
bool rush_update(RushState *state, RushEvent event);
const RushHit *rush_hits(RushState state, uint8_t *count);
RushMountRatio rush_mount_ratio(RushStage stage);

#endif
