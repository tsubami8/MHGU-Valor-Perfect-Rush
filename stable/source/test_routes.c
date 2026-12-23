#ifdef NDEBUG
#undef NDEBUG
#endif
#include "rush_routes.h"
#include "rush_timing.h"

#include <assert.h>
#include <stdio.h>

static void hit_values(RushState state, const unsigned *expected, unsigned expected_count)
{
    uint8_t count;
    const RushHit *hits = rush_hits(state, &count);
    assert(count == expected_count);
    for (unsigned i = 0; i < count; i++)
        assert(hits[i].motion_value[state.profile] == expected[i]);
}

static RushState reach_thrust(RushWindow window, RushProfile profile)
{
    RushState state = {0};
    rush_start(&state, profile, (RushBranches){0});
    for (RushStage stage = RUSH_ENTRY_SLASH; stage < RUSH_THRUST; stage++) {
        assert(state.stage == stage);
        assert(!rush_update(&state, (RushEvent){.pressed = RUSH_A, .window = window}));
        assert(!rush_update(&state, (RushEvent){.pressed = RUSH_X_AND_A, .window = window}));
        assert(!rush_update(&state, (RushEvent){.pressed = RUSH_X, .window = RUSH_WINDOW_CLOSED}));
        assert(rush_update(&state, (RushEvent){.pressed = RUSH_X, .window = window}));
    }
    return state;
}

static void check_thrust_branches(void)
{
    const RushStage x_stage[] = {RUSH_LATCH_AND_EJECT, RUSH_THRUST, RUSH_GU_JUMPING_DOUBLE_SLASH};
    const RushStage a_stage[] = {RUSH_SCALING_SLASH, RUSH_THRUST, RUSH_GU_TRUE_ROUNDSLASH};
    for (unsigned x = RUSH_BRANCH_LEGACY; x <= RUSH_BRANCH_GU; ++x) {
        for (unsigned a = RUSH_BRANCH_LEGACY; a <= RUSH_BRANCH_GU; ++a) {
            for (RushInput button = RUSH_X; button <= RUSH_X_AND_A; ++button) {
                RushState state;
                rush_start(&state, RUSH_SUNBREAK, (RushBranches){x, a});
                const RushEvent tap = {.pressed = RUSH_X, .window = RUSH_WINDOW_TIMED};
                while (state.stage < RUSH_THRUST) assert(rush_update(&state, tap));
                RushEvent branch = {.pressed = button, .window = RUSH_WINDOW_TIMED};
                assert(!rush_update(&state, branch));
                branch.thrust_hit_confirmed = true;
                const RushStage expected = button == RUSH_X ? x_stage[x] :
                                           button == RUSH_A ? a_stage[a] : RUSH_THRUST;
                assert(rush_update(&state, branch) == (expected != RUSH_THRUST));
                assert(state.stage == expected && state.profile == RUSH_SUNBREAK);
                assert(state.branches.x == x && state.branches.a == a);
                if (expected == RUSH_THRUST) {
                    assert(rush_update(&state, (RushEvent){.finished = true}));
                    assert(state.stage == RUSH_INACTIVE);
                }
            }
        }
    }
}

int main(void)
{
    float at;
    assert(rush_ground_press(RUSH_ENTRY_SLASH, 79.0f, &at) == RUSH_WINDOW_CLOSED && at < 0);
    assert(rush_ground_press(RUSH_ENTRY_SLASH, 80.0f, &at) == RUSH_WINDOW_CLOSED && at == 90);
    assert(rush_ground_press(RUSH_ENTRY_SLASH, 95.0f, &at) == RUSH_WINDOW_CLOSED && at == 100);
    assert(rush_ground_press(RUSH_ENTRY_SLASH, 100.0f, &at) == RUSH_WINDOW_TIMED && at == 100);
    assert(rush_ground_press(RUSH_ENTRY_SLASH, 129.0f, &at) == RUSH_WINDOW_TIMED && at == 100);
    assert(rush_ground_press(RUSH_ENTRY_SLASH, 130.0f, &at) == RUSH_WINDOW_CLOSED && at < 0);
    assert(rush_ground_press(RUSH_SECOND, 29.0f, &at) == RUSH_WINDOW_CLOSED && at < 0);
    assert(rush_ground_press(RUSH_SECOND, 30.0f, &at) == RUSH_WINDOW_CLOSED && at == 40);
    assert(rush_ground_press(RUSH_SECOND, 50.0f, &at) == RUSH_WINDOW_TIMED && at == 50);
    assert(rush_ground_press(RUSH_THRUST, 30.0f, &at) == RUSH_WINDOW_CLOSED && at < 0);

    hit_values((RushState){.stage = RUSH_ENTRY_SLASH}, (unsigned[]){30}, 1);
    hit_values((RushState){.stage = RUSH_FIRST, .timed = true}, (unsigned[]){45, 45, 60}, 3);
    hit_values((RushState){.stage = RUSH_FIRST}, (unsigned[]){25, 23, 30}, 3);
    hit_values((RushState){.stage = RUSH_SECOND, .timed = true}, (unsigned[]){55}, 1);
    hit_values((RushState){.stage = RUSH_SECOND}, (unsigned[]){35}, 1);

    RushState sunbreak;
    rush_start(&sunbreak, RUSH_SUNBREAK, (RushBranches){0});
    hit_values(sunbreak, (unsigned[]){40}, 1);
    const RushEvent tap = {.pressed = RUSH_X, .window = RUSH_WINDOW_TIMED};
    assert(rush_update(&sunbreak, tap));
    hit_values(sunbreak, (unsigned[]){30, 35, 30}, 3);
    assert(rush_update(&sunbreak, tap));
    hit_values(sunbreak, (unsigned[]){50}, 1);
    assert(rush_update(&sunbreak, tap));
    hit_values(sunbreak, (unsigned[]){70}, 1);
    hit_values((RushState){.profile = RUSH_SUNBREAK, .stage = RUSH_FIRST}, (unsigned[]){10, 15, 15}, 3);
    hit_values((RushState){.profile = RUSH_SUNBREAK, .stage = RUSH_SECOND}, (unsigned[]){20}, 1);
    hit_values(reach_thrust(RUSH_WINDOW_EARLY, RUSH_SUNBREAK), (unsigned[]){30}, 1);
    const RushState thrust = reach_thrust(RUSH_WINDOW_TIMED, RUSH_ICEBORNE);
    hit_values(thrust, (unsigned[]){65}, 1);
    hit_values(reach_thrust(RUSH_WINDOW_EARLY, RUSH_ICEBORNE), (unsigned[]){45}, 1);
    RushState state = thrust;
    assert(!rush_update(&state, (RushEvent){.pressed = RUSH_A, .window = RUSH_WINDOW_TIMED}));
    assert(!rush_update(&state, (RushEvent){.pressed = RUSH_X, .window = RUSH_WINDOW_TIMED}));
    assert(!rush_update(&state, (RushEvent){.thrust_hit_confirmed = true}));
    assert(state.thrust_hit);
    assert(rush_update(&state, (RushEvent){.finished = true}));
    assert(state.stage == RUSH_INACTIVE);

    const RushEvent eject = {.pressed = RUSH_X, .window = RUSH_WINDOW_TIMED, .thrust_hit_confirmed = true};
    state = thrust;
    assert(rush_update(&state, eject));
    assert(state.stage == RUSH_LATCH_AND_EJECT);
    hit_values(state, (unsigned[]){70}, 1);

    state = reach_thrust(RUSH_WINDOW_EARLY, RUSH_ICEBORNE);
    assert(rush_update(&state, eject));
    hit_values(state, (unsigned[]){45}, 1);

    state = thrust;
    assert(rush_update(&state, (RushEvent){
        .pressed = RUSH_A, .window = RUSH_WINDOW_TIMED, .thrust_hit_confirmed = true
    }));
    assert(state.stage == RUSH_SCALING_SLASH);
    hit_values(state, (unsigned[]){10,20}, 2);
    const RushState airborne = state;

    const struct {
        RushInput button;
        RushStage stage;
        unsigned hit_count;
        unsigned values[3];
        int mount;
    } followups[] = {
        {RUSH_X, RUSH_JUMPING_SLASH, 1, {15}, 30},
        {RUSH_A, RUSH_FALLING_BASH, 1, {69}, 0},
        {RUSH_X_AND_A, RUSH_PLUNGING_THRUST, 3, {30, 30, 30}, 0}
    };
    for (unsigned i = 0; i < sizeof followups / sizeof *followups; i++) {
        state = airborne;
        assert(rush_update(&state, (RushEvent){.pressed = followups[i].button, .window = RUSH_WINDOW_TIMED}));
        assert(state.stage == followups[i].stage);
        hit_values(state, followups[i].values, followups[i].hit_count);
        assert(rush_mount_points(state.stage)==followups[i].mount);
        if (state.stage==RUSH_PLUNGING_THRUST) {
            uint8_t n;
            const RushHit *h=rush_hits(state,&n);
            assert(n==3);
            for(int j=0;j<3;j++) assert(h[j].motion_value[RUSH_GU]==20 && h[j].motion_value[RUSH_ICEBORNE]==30);
        }
        if (state.stage == RUSH_FALLING_BASH) {
            uint8_t count;
            const RushHit *hits = rush_hits(state, &count);
            assert(count == 1 && hits[0].stun == 60 && hits[0].blunt && hits[0].motion_value[RUSH_GU]==46 && hits[0].motion_value[RUSH_ICEBORNE]==69);
        }
    }
    state = airborne;
    assert(rush_update(&state, (RushEvent){.finished = true}));
    assert(state.stage == RUSH_INACTIVE);
    state = thrust;
    assert(rush_update(&state, (RushEvent){
        .pressed = RUSH_A, .window = RUSH_WINDOW_TIMED, .thrust_hit_confirmed = true, .interrupted = true
    }));
    assert(state.stage == RUSH_INACTIVE);
    for (RushStage stage = RUSH_SCALING_SLASH; stage <= RUSH_LATCH_AND_EJECT; ++stage) {
        for (unsigned timed = 0; timed <= 1; ++timed) {
            uint8_t count;
            const RushHit *hits = rush_hits((RushState){.stage = stage, .timed = timed}, &count);
            assert(count);
            for (unsigned i = 0; i < count; ++i)
                assert(hits[i].motion_value[RUSH_ICEBORNE] == hits[i].motion_value[RUSH_SUNBREAK]);
        }
    }
    for (int profile=0;profile<3;profile++) for (unsigned key=1;key<=3;key++) {
        RushState s=reach_thrust(RUSH_WINDOW_TIMED,profile);
        s.imported=true;
        assert(rush_update(&s,(RushEvent){.pressed=RUSH_A,.thrust_hit_confirmed=true,.window=RUSH_WINDOW_TIMED}));
        assert(s.imported && s.stage==RUSH_SCALING_SLASH);
        hit_values(s,(unsigned[]){profile==RUSH_GU?9:14},1);
        assert(rush_update(&s,(RushEvent){.pressed=key,.window=RUSH_WINDOW_TIMED}));
        assert(s.imported && s.stage==RUSH_SCALING_SLASH+key);
        unsigned values[][3]={{14},{52,47},{24,14,14}};
        if(profile==RUSH_GU) for(unsigned j=0;j<key;j++) values[key-1][j]=(2*values[key-1][j]+1)/3;
        hit_values(s,values[key-1],key);
        uint8_t count;
        const RushHit *h=rush_hits(s,&count);
        for(unsigned j=0;j<count;j++) assert(h[j].stun==(key==2?30:0) && h[j].blunt==(key==2));
        RushMountRatio r=rush_mount_ratio(s.stage);
        assert(r.numerator==(key==1?2:1) && r.denominator==(key==3?2:3));
        rush_start(&s,profile,(RushBranches){0});
        assert(!s.imported);
    }
    puts("PASS imported hit counts, MV, stun, mounting and reset");
    check_thrust_branches();
    puts("PASS both profiles, all thrust settings, shared finishers, input timing and interruption");
}
