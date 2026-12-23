#include "rush_routes.h"
#include "rush_settings.h"
#include "rush_timing.h"
#include "rush_air.h"
#include "plunge_grip.h"
#include "rush_flash.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct { uint16_t major, minor, patch; char name[64]; } ForgeInfo;
typedef struct {
    uint32_t address, size;
    void *replacement, *previous;
    bool enabled;
} ForgePatch;
typedef struct {
    void *target, *detour, *previous, *context, **cell;
    bool has_context;
} ForgeHook;

extern uint32_t forge_mem_getMainTextAddr(void);
extern ForgePatch forge_patch_create(uint32_t, const void *, uint32_t, bool);
extern void forge_patch_disable(ForgePatch *);
extern void forge_patch_destroy(ForgePatch *);
extern ForgeHook forge_hook_create(void *, void *, void **);
extern int forge_log(int, const char *, ...);
extern bool forge_input_isDown(unsigned);
typedef struct { float x, y; } ImVec2;
typedef struct { unsigned id, flags; ImVec2 pos, size; } ImGuiViewport;
extern ImGuiViewport *igGetMainViewport(void);
extern void *igGetForegroundDrawList_Nil(void);
extern void ImDrawList_AddCircleFilled(void *, ImVec2 center, float radius, unsigned color, int segments);
extern void ImDrawList_AddQuadFilled(void *, ImVec2 a, ImVec2 b, ImVec2 c, ImVec2 d, unsigned color);

typedef unsigned (*ActionRequest)(uintptr_t player, unsigned type, unsigned action, unsigned flags);
typedef unsigned (*ActionUpdate)(uintptr_t player, unsigned, unsigned, unsigned);
typedef void (__attribute__((pcs("aapcs-vfp"))) *MotionRequest)(
    uintptr_t player, unsigned layer, unsigned motion, unsigned flags, float blend, float start, float speed
);

enum {
    SNS_VTABLE = 0x0194a354,
    REQUEST_SLOT = 0x2f8,
    UPDATE_SLOT = 0x324,
    NATIVE_REQUEST = 0x4ab670,
    NATIVE_UPDATE = 0x1369a7c,
    NATIVE_MOTION = 0x4a1d8c,
    NATIVE_MOTION_PREPARE = 0x482fd8,
    NATIVE_OPEN_HIT = 0x4b7240,
    NATIVE_MONSTER_DAMAGE = 0x370968,
    NATIVE_MOUNT_BUILDUP = 0x29dbf8,
    NATIVE_FLOOR_UPDATE = 0x4e846c,
    MONSTER_MANAGER = 0x1a51fe0,
    PL_STEP = 0x1c,
    PL_HEADING = 0xfec,
    PL_STICK_MAGNITUDE = 0x1410,
    PL_DESIRED_HEADING = 0x14a0,
    PL_POSITION = 0x40,
    PL_VELOCITY = 0x1010,
    PL_GRAVITY = 0x1024,
    PL_FLOOR_Y = 0x10f0,
    PL_AIR_MODE = 0x2505,
    PL_AIR_TAG = 0x2ed3,
    PL_EQUIPMENT = 0x13c4,
    PL_LOCAL_FLAGS = 0x13cc,
    PL_HP = 0x13d6,
    PL_ZONE = 0x1054,
    PL_COMMAND_TABLE = 0x24a8,
    PL_COMMAND_TABLE_ID = 0x24ac,
    PL_ACTION_TYPE = 0x2506,
    PL_ACTION = 0x250a,
    PL_MOTION = 0x4b4,
    PL_MOTION_FLAGS = 0x4b6,
    PL_MOTION_FRAME = 0x500,
    PL_POSE_RATE = 0x50c,
    PL_MOTION_RATE = 0x14b0,
    PL_HIT_ACTIVE = 0x3025,
    PL_HIT_POINT = 0x3040,
    PL_HIT_ID = 0x3054,
    PL_HIT_MV = 0x3058,
    PL_HIT_STUN = 0x3076,
    PL_HIT_WAIT = 0x307c,
    PL_HIT_DURATION = 0x3080,
    PL_HIT_SHAPE = 0x30a8,
    PL_HIT_CONTACT_PART = 0x30cc,
    PL_HIT_CONTACT_ACTOR = 0x30d0,
    PL_HIT_CONTACT_TYPE = 0x30d4,
    PL_HIT_MOUNT_INDEX = 0x30bf,
    PL_STYLE = 0x4d9,
    STYLE_VALOR = 5,
    WEAPON_ACTION = 0x10,
    ADEPT_JUMPING_DOUBLE_SLASH = 48,
    ADEPT_COUNTER_PARAM = 128,
    VALOR_TRUE_ROUNDSLASH = 66,
    VALOR_ATTACK_PARAM = 4096,
    VALOR_BACKHOP = 56,
    VALOR_BACKHOP_ALT = 61,
    VALOR_BACKHOP_TABLE = 2049,
    VALOR_BACKHOP_X = 58,
    VALOR_RETURN = 59,
    PRIVATE_ACTION = 250,
    BUTTON_X = 2,
    BUTTON_A = 0,
    BUTTON_B = 1
};

static ActionRequest original_request;
static ForgePatch request_patch;

static uint32_t read32(uintptr_t address) { return *(const volatile uint32_t *)address; }
static uint16_t read16(uintptr_t address) { return *(const volatile uint16_t *)address; }
static uint8_t read8(uintptr_t address) { return *(const volatile uint8_t *)address; }

static bool local_valor_sns(uintptr_t player)
{
    if (!player || read32(player) != SNS_VTABLE || !(read32(player + PL_LOCAL_FLAGS) & 1))
        return false;
    const uintptr_t equipment = read32(player + PL_EQUIPMENT);
    return equipment && read8(equipment + PL_STYLE) == STYLE_VALOR && read16(player + PL_HP) > 0;
}

#if defined(VALOR_RUSH_BIND_TEST) || defined(VALOR_RUSH_GROUND_TEST)
/* This build exercises the carrier with a native animation for development. */
#ifndef VALOR_RUSH_TEST_MOTION
#define VALOR_RUSH_TEST_MOTION 5006
#endif
static ActionUpdate original_update;
static ForgePatch update_patch;
static uintptr_t actor;
static unsigned zone;
static bool bound;
static RushState rush;

#if defined(VALOR_RUSH_GROUND_TEST)
typedef struct {
    unsigned frame, slot;
    float start, speed;
} RushMotion;

/* Free w01 slots populated by build_motion_bank.py; stage time uses 60 Hz source frames. */
static const RushMotion port_poses[][3] = {
    [RUSH_SCALING_SLASH] = {{0, 247, 0, 1}, {40, 226, 0, 1}},
    [RUSH_JUMPING_SLASH] = {{0, 248, 0, 1}, {74, 228, 0, 1}},
    [RUSH_FALLING_BASH] = {{0, 249, 0, 1.2f}, {66, 230, 0, 1}},
    [RUSH_PLUNGING_THRUST] = {{0, 250, 0, 1}, {89, 235, 0, 1}},
};
static const RushMotion rush_poses[][3] = {
    [RUSH_ENTRY_SLASH] = {{0, 220, 0, 1}},
    [RUSH_FIRST] = {{0, 222, 0, 1}},
    [RUSH_SECOND] = {{0, 223, 0, 1}},
    [RUSH_THRUST] = {{0, 224, 0, 1}},
    [RUSH_SCALING_SLASH] = {{0, 2101, 40, 1}},
    [RUSH_JUMPING_SLASH] = {{0, 227, 0, 1}},
    [RUSH_FALLING_BASH] = {{0, 0, 0, 1}},
    [RUSH_PLUNGING_THRUST] = {{0, 234, 0, 1}, {89, 235, 0, 1}},
    [RUSH_LATCH_AND_EJECT] = {{0, 238, 0, 1.18f}},
};

typedef struct {
    float frame, queued_at, thrust_contact_frame;
    unsigned pose, hit, buttons, blocked_buttons;
    uint16_t attack_id;
    uintptr_t thrust_target, applied_mount[10];
    float anchor[3], saved_gravity, takeoff_y;
    int anchor_bone, weak_bone;
    uintptr_t weak_list, weak_target, weak_part;
    float weak_anchor[3];
    bool snapped;
    uint16_t stage_heading, air_heading;
    bool air_heading_queued, air_heading_locked;
    float ready_blend_at, roll_until;
    uint16_t roll_heading;
    bool roll_aimed;
    bool b_down, roll, art;
    uint16_t art_type, art_action, art_flags;
    RushInput air_queue, thrust_queue;
    uint8_t saved_air_mode, saved_air_tag;
    bool rumbled, collider_open, began, cue_played, air, landed, point_valid, attached, launched;
    float launched_at, last_y, blocked, stage_age;
    unsigned no_step;
} RushCarrier;
static RushCarrier ground;
static struct {
    uintptr_t player;
    unsigned buttons, neutral_heading, heading;
    bool queued, stick;
} hop;
typedef struct { uintptr_t bank, request; } RushCue;
static RushCue timing_sound, precision_sound;
enum { PRECISION_FLASH_FRAMES = 30 };
static float cue_remaining, recovery_age;
static bool recovering, precise_flash;
static bool plunge_contact;
static float plunge_next;
static volatile unsigned cue_opacity;
static float cue_x, cue_y;
static bool cue_visible;
static void project_cue(uintptr_t camera);
static struct {
    float pos[3], x, y, life, size;
    bool visible, shield, plunge;
    unsigned packet, stage;
} impact;
static void (*original_camera)(uintptr_t);

typedef void (*MonsterDamage)(uintptr_t, uintptr_t, uintptr_t, const float *,
                              uintptr_t, uintptr_t, uintptr_t, uintptr_t);
typedef void (*MountBuildup)(uintptr_t, uintptr_t, unsigned, unsigned);
static MonsterDamage original_monster_damage;
static MountBuildup original_mount_buildup;
static ActionUpdate original_floor;
static uintptr_t mount_context_target;
static struct MountRemainder {
    uintptr_t target;
    unsigned zone;
    unsigned sixths;
} mount_remainders[10];

static float read_float(uintptr_t at) { return *(const volatile float *)at; }
static void write_float(uintptr_t at, float value) { *(volatile float *)at = value; }
static void write16(uintptr_t at, uint16_t value) { *(volatile uint16_t *)at = value; }
static void write8(uintptr_t at, uint8_t value) { *(volatile uint8_t *)at = value; }

static unsigned held_buttons(void)
{
    return (forge_input_isDown(BUTTON_X) ? 1 : 0) | (forge_input_isDown(BUTTON_A) ? 2 : 0);
}

static bool stick_active(uintptr_t player)
{
    return (int16_t)read16(player + PL_STICK_MAGNITUDE) > 49;
}

static uint16_t stick_heading(uintptr_t player)
{
    return (uint16_t)((unsigned (*)(uintptr_t))0x47f5d0)(player);
}

static void face_heading(uintptr_t player, uint16_t heading)
{
    *(volatile uint32_t *)(player + PL_HEADING) = heading;
    *(volatile uint32_t *)(player + PL_DESIRED_HEADING) = heading;
}

/* All three hits of the first X share a single aim allowance. Sample only
 * during a wind-up, relative to the facing at the start of this X stage. */
static void aim_ground(uintptr_t player, const RushGroundTiming *timing)
{
    uint8_t count;
    rush_hits(rush, &count);
    if (ground.hit >= count || !stick_active(player)) return;
    if (ground.hit) {
        const RushHitWindow *last = &timing->hits[ground.hit - 1];
        if (ground.frame < last->first_frame + last->frames) return;
    }
    int turn = (int16_t)(stick_heading(player) - ground.stage_heading);
    const int limit = 3277; /* 18 degrees in GU yaw units */
    if (turn > limit) turn = limit;
    if (turn < -limit) turn = -limit;
    face_heading(player, ground.stage_heading + turn);
}

static void load_cue(RushCue *cue, const char *path)
{
    if (cue->request) return;
    if (!cue->bank) {
        const uintptr_t manager = read32(0x2326a64);
        if (!manager) return;
        cue->bank = ((uintptr_t (*)(uintptr_t,uintptr_t,const char *,unsigned))read32(read32(manager)+0x30))(
            manager, 0x2324df0, path, 1);
    }
    if (!cue->bank || !(read8(cue->bank+0x50)&1) || read32(cue->bank+0x68)!=3) return;
    const uintptr_t objects = read32(cue->bank+0x64);
    if (!objects) return;
    for (unsigned i=0;i<3;++i) {
        const uintptr_t object = read32(objects+4*i);
        if (object && read32(object)==0x1994210 && (read8(object+0x50)&1) && read32(object+0x68)==1)
            cue->request = object;
    }
}

static bool play_cue(uintptr_t player, const RushCue *cue)
{
    const uintptr_t manager = read32(0x1a96f5c);
    if (!manager || !cue->request) return false;
    ((void (*)(uintptr_t,unsigned,uintptr_t,unsigned,uintptr_t,uintptr_t,uintptr_t))0x6ee980)(
        manager,read8(player+0x111a)?13:12,cue->request,0,player,player+PL_POSITION,player);
    return true;
}

static void flash_cue(uintptr_t player)
{
    precise_flash = false;
    cue_remaining = 20;
    cue_opacity = 255;
    if (play_cue(player, &timing_sound))
        forge_log(1,"[valor-rush] charge cue played");
}

static RushInput pressed_button(void)
{
    const unsigned previous = ground.buttons;
    ground.buttons = held_buttons();
    return (ground.buttons & ~previous) ? (RushInput)ground.buttons : RUSH_NO_INPUT;
}

static bool own_collider(uintptr_t player)
{
    return ground.collider_open && read16(player + PL_HIT_ID) == ground.attack_id;
}

static void close_hit(uintptr_t player)
{
    if (own_collider(player))
        write8(player + PL_HIT_ACTIVE, 0);
    ground.collider_open = false;
}

static uintptr_t monster_data(uintptr_t target)
{
    const uintptr_t manager = read32(MONSTER_MANAGER);
    if (!target || !manager)
        return 0;
    for (unsigned slot = 0; slot < 10; ++slot) {
        if (read32(manager + 0x1c + 4 * slot) == target) {
            const uintptr_t data = read32(target + 0x1428);
            if (data && read16(data + 0x1b6) < 10000 && read8(target + PL_ZONE) == zone)
                return data;
            break;
        }
    }
    return 0;
}

static uintptr_t contact_monster(uintptr_t player)
{
    if (!own_collider(player) || read8(player + PL_HIT_CONTACT_TYPE) != 1 ||
        !read32(player + PL_HIT_CONTACT_PART))
        return 0;
    const uintptr_t target = read32(player + PL_HIT_CONTACT_ACTOR);
    return monster_data(target) ? target : 0;
}

static const float *bone_matrix(uintptr_t monster, int bone)
{
    const uintptr_t vt = read32(monster);
    const uintptr_t slot = bone < 0 ? 0x54 : 0xd0;
    return ((const float *(*)(uintptr_t, int))read32(vt + slot))(monster, bone);
}

#include "blade_wake.h"

/* Sample only the local hunter's camera. Use the native non-jittered HUD transforms. */
static bool port_air(void) {
    return rush.imported && rush.stage>=RUSH_SCALING_SLASH && rush.stage<=RUSH_PLUNGING_THRUST;
}

static void sample_camera(uintptr_t camera)
{
    original_camera(camera);
    if (actor && (cue_opacity || port_air()) && read32(camera + 0x85c) == actor)
        project_cue(camera);
}

static void project_cue(uintptr_t camera)
{
    cue_visible = false;
    const float *hand = bone_matrix(actor, 0);
    if (!hand)
        return;
    float view[16] __attribute__((aligned(16))), proj[16] __attribute__((aligned(16)));
    ((void (*)(uintptr_t, float *))0x21c380)(camera, view);
    ((void (*)(uintptr_t, float *))0x21c3a0)(camera, proj);
    if (port_air()) sample_blade(view,proj);
    impact.visible=false;
    for (unsigned k=0;k<2;++k) {
        if (k && impact.life<=0) break;
        const float *p=k?impact.pos:hand+12;
        float eye[4];
        for (unsigned i=0;i<4;++i)
            eye[i]=p[0]*view[i]+p[1]*view[4+i]+p[2]*view[8+i]+view[12+i];
        if (!(eye[2]<-1)) continue;
        const float x=eye[0]*proj[0]/-eye[2], y=eye[1]*proj[5]/-eye[2];
        if (!(x>-1 && x<1 && y>-1 && y<1)) continue;
        if (!k) {cue_x=x;cue_y=y;cue_visible=true;}
        else {
            impact.x=x;impact.y=y;
            const float z=720.f/-eye[2];
            impact.size=z<.55f?.55f:z>1.2f?1.2f:z;
            impact.visible=true;
        }
    }
}

static bool anchor_point(const float *m, const float *point, float *local)
{
    const float a = m[0], b = m[4], c = m[8], d = m[1], e = m[5], f = m[9];
    const float g = m[2], h = m[6], i = m[10];
    const float inv[3][3] = {
        {e * i - f * h, c * h - b * i, b * f - c * e},
        {f * g - d * i, a * i - c * g, c * d - a * f},
        {d * h - e * g, b * g - a * h, a * e - b * d},
    };
    const float det = a * inv[0][0] + b * inv[1][0] + c * inv[2][0];
    if (!(det < -0.000001f || det > 0.000001f))
        return false;
    for (unsigned row = 0; row < 3; ++row) {
        float projected = 0.0f;
        for (unsigned axis = 0; axis < 3; ++axis)
            projected += inv[row][axis] * (point[axis] - m[12 + axis]);
        local[row] = projected / det;
        if (!(local[row] > -500 && local[row] < 500))
            return false;
    }
    return true;
}

static bool capture_anchor(uintptr_t player, uintptr_t monster)
{
    const uintptr_t part = read32(player + PL_HIT_CONTACT_PART);
    float point[3], best_distance = 160000.0f;
    for (unsigned c = 0; c < 3; ++c) {
        point[c] = read_float(player + PL_HIT_POINT + 4 * c);
        const float reach = point[c] - read_float(player + PL_POSITION + 4 * c);
        if (!(reach > -400 && reach < 400))
            return false;
    }
    const float *closest = 0;
    for (unsigned i = 0; i < 2; ++i) {
        const uint16_t joint = read16(part + 2 * i);
        if (joint > 255)
            continue;
        const int bone = joint == 255 ? -1 : joint;
        const float *m = bone_matrix(monster, bone);
        if (!m)
            continue;
        float distance = 0.0f;
        for (unsigned c = 0; c < 3; ++c) {
            const float separation = point[c] - m[12 + c];
            distance += separation * separation;
        }
        if (distance < best_distance) {
            closest = m;
            best_distance = distance;
            ground.anchor_bone = bone;
        }
    }
    return closest && anchor_point(closest, point, ground.anchor);
}

/* GU keeps the live cut/blunt/shot row per part, including state changes.
 * Read only the eight standard slots. Ignore padded rows. */
static unsigned cut_value(uintptr_t data,uintptr_t part) {
    unsigned id=read8(part+6);
    if(id>=8)return 0;
    uintptr_t row=read32(data+0x418+4*id);
    if(!row)return 0;
    unsigned cut=read8(row);
    if(cut>100 || (cut==100 && read8(row+1)==100 && read8(row+2)==100 && read8(row+3)==100))return 0;
    return cut;
}
static uintptr_t hurt_parts(uintptr_t monster) {
    return ((uintptr_t (*)(uintptr_t))0x2710b0)(monster);
}
static bool active_part(uintptr_t monster,uintptr_t part) {
    if(read16(part+10)&0x8152)return false;
    return !((unsigned (*)(uintptr_t,unsigned))read32(read32(monster)+0x370))(monster,read16(part+12));
}
static bool weak_surface(uintptr_t shape,const float *p,float *out,float *dist) {
    unsigned kind=read8(shape);
    float radius=read_float(shape+4);
    if(kind<1 || kind>3 || !(radius>0 && radius<800))return false;
    float delta[3],axis[3],dot=0,len=0,d2=0;
    for(unsigned c=0;c<3;c++) {
        float a=read_float(shape+8+4*c);
        delta[c]=p[c]-a;
        axis[c]=kind==1?0:read_float(shape+20+4*c)-a;
        len+=axis[c]*axis[c];dot+=axis[c]*delta[c];
    }
    float t=len>.001f ? dot/len : 0;
    if(t<0)t=0;
    if(t>1)t=1;
    for(unsigned c=0;c<3;c++) {
        delta[c]-=axis[c]*t;
        d2+=delta[c]*delta[c];
    }
    if(!(d2>=0 && d2<1000000))return false;
    float d=wake_sqrt(d2);
    *dist=d>radius?d-radius:0;
    /* Seat just inside the surface, never pull to the middle of a large limb. */
    float factor=d>radius*.85f ? 1-radius*.85f/d : 0;
    for(unsigned c=0;c<3;c++)out[c]=p[c]-factor*delta[c];
    return true;
}

static void select_weak_anchor(uintptr_t manager,uintptr_t monster,uintptr_t data,
                               uintptr_t original,const float *point) {
    if(!manager || !original || !data || !point || ground.weak_target)return;
    uintptr_t list=hurt_parts(monster);
    unsigned base=read32(data+0x500);
    if(!list || base>=256 || original<list || (original-list)%44 || (original-list)/44>=256-base)return;
    ground.weak_target=monster;
    unsigned old=cut_value(data,original);
    if(old>=45) {
        forge_log(1,"[valor-rush] original weak cut %u",old);
        return;
    }
    float best=200.f;
    unsigned selected=0;
    for(unsigned i=0;i<256-base;i++) {
        uintptr_t part=list+i*44;
        if(read16(part)==65535)break;
        unsigned cut=cut_value(data,part);
        if(cut<45 || !active_part(monster,part))continue;
        float q[3],distance;
        if(!weak_surface(manager+0x1c+(base+i)*32,point,q,&distance) || distance>best ||
           (ground.weak_part && distance==best && cut<=selected))continue;
        float nearest=160000.f,local[3];int joint=-2;
        for(unsigned j=0;j<2;j++){
            unsigned bone=read16(part+2*j);
            if(bone>=255)continue;
            const float *m=bone_matrix(monster,bone);
            if(!m)continue;
            float d2=0;
            for(unsigned c=0;c<3;c++){float d=m[12+c]-q[c];d2+=d*d;}
            float tmp[3];
            if(d2<nearest && anchor_point(m,q,tmp)){
                nearest=d2;joint=(int)bone;
                for(unsigned c=0;c<3;c++)local[c]=tmp[c];
            }
        }
        if(joint<0)continue;
        ground.weak_list=list;ground.weak_part=part;ground.weak_bone=joint;
        for(unsigned c=0;c<3;c++)ground.weak_anchor[c]=local[c];
        best=distance;selected=cut;
    }
    forge_log(1,"[valor-rush] weak candidate cut %u -> %u distance %u",old,selected,(unsigned)best);
}
static bool still_weak(uintptr_t target,uintptr_t data) {
    return data && ground.weak_part && ground.weak_target==target && hurt_parts(target)==ground.weak_list &&
           cut_value(data,ground.weak_part)>=45 && active_part(target,ground.weak_part);
}

static void mount_buildup(uintptr_t target, uintptr_t part, unsigned native, unsigned player_slot)
{
    const int points = rush_mount_points(rush.stage);
    const RushMountRatio ratio = rush_mount_ratio(rush.stage);
    if (!mount_context_target || mount_context_target != target || (rush.imported ? (!ratio.numerator || !native) : points<0)) {
        original_mount_buildup(target, part, native, player_slot);
        return;
    }
    const uintptr_t data = monster_data(target);
    if (!data)
        return;
    if (!rush.imported && (!points || !native)) return;
    unsigned i = 0;
    while (i < 10 && ground.applied_mount[i] && ground.applied_mount[i] != target)
        ++i;
    if (i == 10 || ground.applied_mount[i])
        return;
    ground.applied_mount[i] = target;

    if (!rush.imported) {
        original_mount_buildup(target, part, (unsigned)points, player_slot);
        forge_log(1, "[valor-rush] mount stage %u native %u applied %u", rush.stage, native, (unsigned)points);
        return;
    }
    unsigned slot = 0;
    while (slot < 9 && mount_remainders[slot].target && mount_remainders[slot].target != target)
        ++slot;
    struct MountRemainder *remainder = &mount_remainders[slot];
    if (remainder->target != target || remainder->zone != zone)
        *remainder = (struct MountRemainder){.target = target, .zone = zone};
    /* GU accepts integral packets. Carry the fractional sixths per target. */
    const unsigned combined = remainder->sixths + native * ratio.numerator * (ratio.denominator == 3 ? 2 : 3);
    const unsigned applied = combined / 6;
    const uint16_t previous = read16(data + 0x4da);
    if (applied)
        original_mount_buildup(target, part, applied, player_slot);
    if (!applied || read16(data + 0x4da) != previous)
        remainder->sixths = combined % 6;
    forge_log(1, "[valor-rush] mount stage %u native %u applied %u", rush.stage, native, applied);
}

#include "rush_rumble.h"
static void monster_damage(uintptr_t manager, uintptr_t attack, uintptr_t target,
                           const float *point, uintptr_t v1, uintptr_t v2,
                           uintptr_t part, uintptr_t shape)
{
    if (!actor || attack != actor + 0x3020 || !own_collider(actor)) {
        original_monster_damage(manager, attack, target, point, v1, v2, part, shape);
        return;
    }
    if (rush.stage == RUSH_LATCH_AND_EJECT && target != ground.thrust_target)
        return;
    if (rush.stage == RUSH_PLUNGING_THRUST && !ground.landed && !plunge_contact) {
        plunge_contact = true;
        plunge_next = ground.frame + 7.0f;
    }
    const uintptr_t previous_target = mount_context_target;
    mount_context_target = target;
    const uintptr_t data = monster_data(target);
    if (rush.stage==RUSH_THRUST && rush.branches.x==RUSH_BRANCH_LEGACY)
        select_weak_anchor(manager,target,data,part,point);
    if (rush.stage==RUSH_LATCH_AND_EJECT && ground.snapped && still_weak(target,data)) {
        part=ground.weak_part;
        forge_log(1,"[valor-rush] eject weak hit cut %u",cut_value(data,part));
    }
    if (data && !ground.rumbled) { ground.rumbled=true; rush_rumble(); }
    const unsigned hp = data ? read32(data + 0x370) : 0;
    original_monster_damage(manager, attack, target, point, v1, v2, part, shape);
    if (data)
        forge_log(1, "[valor-rush] contact stage %u packet %u bone %u hp %u->%u frame %u",
                  rush.stage, ground.hit, part ? read16(part) : 255, hp, read32(data + 0x370),(unsigned)ground.frame);
    if (data && port_air() &&
        (impact.stage!=(unsigned)rush.stage || impact.packet!=ground.hit)) {
        bool valid=true;
        for (unsigned i=0;i<3;++i) {
            const float p=read_float(actor+PL_HIT_POINT+4*i);
            const float delta=p-read_float(actor+PL_POSITION+4*i);
            if (!(delta>-440 && delta<440)) valid=false;
            impact.pos[i]=p;
        }
        impact.shield=rush.stage==RUSH_FALLING_BASH;
        impact.plunge=rush.stage==RUSH_PLUNGING_THRUST;
        impact.stage=rush.stage; impact.packet=ground.hit;
        impact.visible=false;
        impact.life=valid?9.f:0.f;
    }
    mount_context_target = previous_target;
}

/* GU's command reader can retain a weapon request across an action change.
 * Reject that request until its short input history expires. A new face-button
 * edge after standing hands control back to the native dispatcher immediately. */
static struct {
    uintptr_t player;
    unsigned zone, held;
    float quiet;
} landing_input;

static void discard_buffered_attacks(uintptr_t player)
{
    landing_input.player = player;
    landing_input.zone = zone;
    landing_input.held = held_buttons();
    landing_input.quiet = 0;
}

static void sample_landing_input(uintptr_t player, bool tick)
{
    if (landing_input.player != player)
        return;
    const unsigned held = held_buttons();
    if (read8(player + PL_ZONE) != landing_input.zone ||
        read16(player + PL_HP) == 0 || (held & ~landing_input.held)) {
        landing_input.player = 0;
        return;
    }
    landing_input.held = held;
    if (tick && !held) {
        const float dt = read_float(player + PL_STEP);
        if (dt > 0 && dt <= 8) landing_input.quiet += dt;
        if (landing_input.quiet >= 12) landing_input.player = 0;
    }
}

static unsigned floor_update(uintptr_t player, unsigned b, unsigned c, unsigned d)
{
    sample_landing_input(player, true);
    if (player != actor || !ground.air || read8(player + PL_ZONE) != zone ||
        read16(player + PL_ACTION_TYPE) != WEAPON_ACTION || read16(player + PL_ACTION) != PRIVATE_ACTION)
        return original_floor(player, b, c, d);
    /* Retain native floor collision. The generic jump action is already
     * represented by the private carrier's aerial state. */
    const uint8_t tag = read8(player + PL_AIR_TAG);
    write8(player + PL_AIR_MODE, 2);
    write8(player + PL_AIR_TAG, 0);
    const unsigned result = original_floor(player, b, c, d);
    write8(player + PL_AIR_TAG, tag);
    return result;
}

/* GU chooses equipped-model offsets per weapon part. Sample the normal drawn
 * position so custom motion IDs can reuse the correct grip for each model. */
static ActionUpdate original_placement;
static struct Grip {
    uintptr_t owner, object;
    unsigned joint, kind;
    uint32_t pose[12];
} grips[4];
/* GU stores position, orientation (XYZW) and scale consecutively.
 * Apply the original socket delta around the hand, including the change
 * of grip pivot. Always start from the drawn equipment's own transform. */
static void plunge_grip(uintptr_t owner, uintptr_t sword)
{
    const struct Grip *g = &grips[0];
    if (actor != owner || rush.stage != RUSH_PLUNGING_THRUST ||
        !sword || g->object != sword || g->owner != owner)
        return;
    const unsigned motion = read16(owner + PL_MOTION);
    const float (*samples)[7];
    unsigned last;
    switch (motion) {
    case 0x5fa: case 0x5ea: samples = grip_117; last = 89; break;
    case 0x5eb: samples = grip_118; last = 52; break;
    case 0x5ec: samples = grip_119; last = 122; break;
    default: return;
    }
    const float frame = read_float(owner + PL_MOTION_FRAME);
    const unsigned index = frame > 0 ? (frame < last ? (unsigned)frame : last) : 0;
    const float *v = samples[index];
    float b[8];
    __builtin_memcpy(b,g->pose,sizeof b);
    const float x=v[0], y=v[1], z=v[2], w=v[3];
    const float tx=2*(y*b[2]-z*b[1]), ty=2*(z*b[0]-x*b[2]), tz=2*(x*b[1]-y*b[0]);
    write_float(sword+0x40,b[0]+w*tx+y*tz-z*ty+v[4]);
    write_float(sword+0x44,b[1]+w*ty+z*tx-x*tz+v[5]);
    write_float(sword+0x48,b[2]+w*tz+x*ty-y*tx+v[6]);
    write_float(sword+0x50,w*b[4]+x*b[7]+y*b[6]-z*b[5]);
    write_float(sword+0x54,w*b[5]-x*b[6]+y*b[7]+z*b[4]);
    write_float(sword+0x58,w*b[6]+x*b[5]-y*b[4]+z*b[7]);
    write_float(sword+0x5c,w*b[7]-x*b[4]-y*b[5]-z*b[6]);
}
static unsigned placement(uintptr_t object, unsigned owner, unsigned role, unsigned flags)
{
    const unsigned result=original_placement(object,owner,role,flags);
    if(!local_valor_sns(owner)) return result;
    unsigned index=0;
    while(index<4 && read32(owner+0x23a0+index*4)!=object) ++index;
    if(index>=2) return result;
    const unsigned joint=read32(object+0x13cc);
    const unsigned kind=read32(object+0x13d4);
    struct Grip *g=&grips[index];
    if (actor!=owner) {
        if((joint==8 || joint==12 || joint==11) &&
           read16(owner+PL_ACTION_TYPE)==WEAPON_ACTION && read16(owner+PL_ACTION)!=PRIVATE_ACTION) {
            if (g->object!=object)
                forge_log(1,"[valor-rush] drawn part %u role %u joint %u kind %u",index,role,joint,kind);
            g->owner=owner; g->object=object; g->joint=joint; g->kind=kind;
            for(unsigned i=0;i<12;++i) g->pose[i]=read32(object+0x40+4*i);
        }
        return result;
    }
    if(g->owner!=owner || g->object!=object) return result;
    for(unsigned i=0;i<12;++i) *(volatile uint32_t *)(object+0x40+4*i)=g->pose[i];
    if (index == 0) plunge_grip(owner,object);
    *(volatile uint32_t *)(object+0x13cc)=g->joint;
    *(volatile uint32_t *)(object+0x13d4)=g->kind;
    *(volatile uint32_t *)(object+0x1408)=0;
    ((void (*)(uintptr_t,uintptr_t,unsigned))read32(read32(object)+0x48))(object,owner,g->joint);
    return result;
}

/* A private generator keeps voice choices independent of GU combat RNG. */
static uint32_t voice_seed, voice_ticks;
static unsigned light_voice_slot(uintptr_t player, unsigned slot)
{
    if (slot != 220 && slot != 222 && slot != 223) return slot;
    if (!voice_seed) {
        voice_seed = (uint32_t)player ^ (voice_ticks * 0x9e3779b9u) ^ read16(player + PL_HEADING);
        if (!voice_seed) voice_seed = 0x389ba7c5u;
    }
    voice_seed ^= voice_seed << 13;
    voice_seed ^= voice_seed >> 17;
    voice_seed ^= voice_seed << 5;
    const unsigned variant = voice_seed >> 31;
    forge_log(1,"[valor-rush] light stage %u voice 0%u",rush.stage,3+variant);
    if (!variant) return slot;
    return slot == 220 ? 243 : slot == 222 ? 244 : 245;
}

static void play_next_pose(uintptr_t player)
{
    if (ground.pose >= 3 || ground.landed)
        return;
    const RushMotion *pose = &(port_air() ? port_poses : rush_poses)[rush.stage][ground.pose];
    if (!pose->slot || ground.frame < pose->frame)
        return;
    const unsigned slot = rush.stage == RUSH_LATCH_AND_EJECT && !rush.timed ? 241 : light_voice_slot(player, pose->slot);
    /* Finish the crossfade before the first strike. Keep authored clip joins. */
    const float blend = ground.pose ? 4.0f :
        !rush.imported && rush.stage == RUSH_JUMPING_SLASH ? 8.0f :
        rush.stage == RUSH_FIRST ? 5.0f :
        rush.stage == RUSH_SECOND || rush.stage == RUSH_THRUST ||
        rush.stage == RUSH_SCALING_SLASH ? 6.0f : 4.0f;
    ((MotionRequest)NATIVE_MOTION)(player, 0, 5000 + slot, 0x81, blend, pose->start, pose->speed);
    write_float(player + PL_POSE_RATE, pose->speed);
    write_float(player + PL_MOTION_RATE, pose->speed);
    ++ground.pose;
    forge_log(1, "[valor-rush] carrier animation %x", read16(player + PL_MOTION));
}

static void begin_stage(uintptr_t player)
{
    close_hit(player);
    ground.stage_age = 0;
    ground.frame = 0;
    ground.queued_at = -1;
    ground.pose = ground.hit = 0;
    ground.stage_heading = read16(player + PL_HEADING);
    ground.roll = ground.art = false;
    if (rush.stage <= RUSH_THRUST) {
        ground.thrust_target = 0;
        ground.point_valid = false;
    }
    for (unsigned i = 0; i < 10; ++i)
        ground.applied_mount[i] = 0;
    ground.began = true;
    ground.cue_played = false;
    ground.air_queue = RUSH_NO_INPUT;
    ground.thrust_queue = RUSH_NO_INPUT;
    plunge_contact = false;
    const bool jump = !rush.imported && rush.stage==RUSH_JUMPING_SLASH;
    if (rush.imported || rush.stage!=RUSH_FALLING_BASH)
        ((void (*)(uintptr_t, unsigned, unsigned, unsigned))NATIVE_MOTION_PREPARE)(player, jump?2:0, jump, 0);
    play_next_pose(player);
    forge_log(1, "[valor-rush] %s stage %u timed %u",
              rush.stage <= RUSH_THRUST ? "ground" : "air", rush.stage, rush.timed);
}

static unsigned plunge_shape(uintptr_t player)
{
    if (read16(player + PL_MOTION) != (rush.imported ? 0x5fa : 0x5ea))
        return 40;
    const float frame = read_float(player + PL_MOTION_FRAME);
    return frame >= 17 ? 40 : frame < 9 ? 22 : 22 + (unsigned)frame - 8;
}

static void hit_tick(uintptr_t player, const RushHitWindow *windows)
{
    uint8_t count;
    const RushHit *hits = rush_hits(rush, &count);
    const float frame = ground.frame;
    if (ground.collider_open) {
        const RushHitWindow *prior = &windows[ground.hit - 1];
        if (frame >= prior->first_frame + prior->frames)
            close_hit(player);
    }
    if (ground.hit >= count)
        return;
    const RushHitWindow *window = &windows[ground.hit];
    if (frame < window->first_frame)
        return;
    const RushHit *hit = &hits[ground.hit++];
    if (frame >= window->first_frame + window->frames)
        return;
    const uint16_t previous_id = read16(player + PL_HIT_ID);
    /* Native sword and shield rows choose their normal damage type and joints.
     * Override only this new collider instance's power and active interval. */
    const bool plunge=!rush.imported && rush.stage==RUSH_PLUNGING_THRUST;
    const unsigned template_row = plunge ? 14 : hit->blunt ? (ground.landed ? 10 : 9) : 1;
    ((void (*)(uintptr_t, unsigned, unsigned, unsigned))NATIVE_OPEN_HIT)(player, 0, template_row, plunge ? 3 : 0);
    ground.attack_id = read16(player + PL_HIT_ID);
    if (ground.attack_id == previous_id)
        return;
    const unsigned motion_value = hit->motion_value[rush.profile];
    write16(player + PL_HIT_MV, motion_value);
    write8(player + PL_HIT_STUN, hit->stun);
    /* Extra profiles 33..41 are private to this JR bank. */
    unsigned shape = 20; /* Iceborne eject retains its original profile. */
    switch (rush.stage) {
    case RUSH_ENTRY_SLASH:
    case RUSH_FIRST:
    case RUSH_SECOND: shape = rush.stage == RUSH_ENTRY_SLASH ? 33 : (hit->blunt ? 39 : 38); break;
    case RUSH_THRUST: shape = 35; break;
    case RUSH_SCALING_SLASH: shape = 41; break;
    case RUSH_JUMPING_SLASH: shape = 36; break;
    case RUSH_FALLING_BASH: shape = ground.landed ? 37 : 34; break;
    case RUSH_PLUNGING_THRUST: shape = plunge_shape(player); break;
    default: break;
    }
    *(volatile uint32_t *)(player + PL_HIT_SHAPE) = shape;
    if (!rush.imported && rush_mount_points(rush.stage)>=0)
        write8(player + PL_HIT_MOUNT_INDEX, rush_mount_points(rush.stage) ? 2 : 0);
    else if (rush_mount_ratio(rush.stage).numerator)
        write8(player + PL_HIT_MOUNT_INDEX, 2);
    write_float(player + PL_HIT_WAIT, 0.0f);
    write_float(player + PL_HIT_DURATION, window->first_frame + window->frames - frame);
    write8(player + PL_HIT_ACTIVE, 1);
    ground.rumbled = false;
    ground.collider_open = true;
    forge_log(1, "[valor-rush] hit stage %u part %u mv %u stun %u frame %u", rush.stage, ground.hit,
              motion_value, hit->stun,(unsigned)frame);
}

static void begin_air(uintptr_t player, float vertical, float gravity)
{
    if (!ground.air) {
        ground.air_heading_queued = ground.air_heading_locked = false;
        ground.roll_until = -1;
        ground.roll_aimed = false;
        ground.b_down = forge_input_isDown(BUTTON_B);
        ground.ready_blend_at = -1.0f;
        ground.saved_air_mode = read8(player + PL_AIR_MODE);
        ground.saved_air_tag = read8(player + PL_AIR_TAG);
        ground.saved_gravity = read_float(player + PL_GRAVITY);
    }
    ground.air = true;
    ground.landed = false;
    write8(player + PL_AIR_MODE, 2);
    write8(player + PL_AIR_TAG, 1);
    write_float(player + PL_VELOCITY, 0);
    write_float(player + PL_VELOCITY + 4, vertical);
    write_float(player + PL_VELOCITY + 8, 0);
    write_float(player + PL_GRAVITY, gravity);
}

static void end_air(uintptr_t player)
{
    if (!ground.air)
        return;
    ground.air = false;
    write8(player + PL_AIR_MODE, ground.saved_air_mode);
    write8(player + PL_AIR_TAG, ground.saved_air_tag);
    write_float(player + PL_GRAVITY, ground.saved_gravity);
}

static void begin_latch(uintptr_t player)
{
    const uintptr_t data = monster_data(ground.thrust_target);
    ground.attached = ground.point_valid && data && (int32_t)read32(data + 0x370) > 0;
    ground.launched = false;
    if (!ground.attached)
        return;
    if(still_weak(ground.thrust_target,data)) {
        ground.snapped=true;
        ground.anchor_bone=ground.weak_bone;
        for(unsigned i=0;i<3;i++)ground.anchor[i]=ground.weak_anchor[i];
        forge_log(1,"[valor-rush] weak latch bone %u",(unsigned)ground.anchor_bone);
    }
    begin_air(player, 0.0f, 0.0f);
}

static bool tick_latch(uintptr_t player)
{
    static const RushHitWindow eject[] = {{28, 5}};
    const uintptr_t data = monster_data(ground.thrust_target);
    if (ground.attached && (!data || (int32_t)read32(data + 0x370) <= 0))
        return false;
    if (ground.attached) {
        const float *m = bone_matrix(ground.thrust_target, ground.anchor_bone);
        if (!m)
            return false;
        for (unsigned c = 0; c < 3; ++c) {
            float position = m[12 + c] + m[c] * ground.anchor[0] +
                             m[4 + c] * ground.anchor[1] + m[8 + c] * ground.anchor[2];
            if (c == 1)
                position -= 28.0f;
            const uintptr_t coordinate = player + PL_POSITION + 4 * c;
            const float previous = read_float(coordinate);
            const float delta = position - previous;
            if (!(delta > -800 && delta < 800))
                return false;
            write_float(coordinate, previous + (delta < -46 ? -46 : delta > 46 ? 46 : delta));
        }
        hit_tick(player, eject);
        if (ground.frame >= 36) {
            ground.attached = false;
            ground.launched = true;
            ground.launched_at = ground.frame;
            ground.last_y = read_float(player+PL_POSITION+4);
            ground.blocked = 0;
            begin_air(player, 8.0f, -0.41f);
            const float qx = read_float(player + 0x50), qy = read_float(player + 0x54);
            const float qz = read_float(player + 0x58), qw = read_float(player + 0x5c);
            write_float(player + PL_VELOCITY, -15.0f * 2 * (qx * qz + qw * qy));
            write_float(player + PL_VELOCITY + 8, -15.0f * (1 - 2 * (qx * qx + qy * qy)));
            forge_log(1, "[valor-rush] ejected from %x", ground.thrust_target);
        }
    }
    return ground.attached || ground.launched;
}

static void sample_air_heading(uintptr_t player)
{
    if (stick_active(player)) {
        ground.air_heading = stick_heading(player);
        ground.air_heading_queued = true;
    }
}


static bool update_rise_height(uintptr_t player)
{
    const float f = ground.frame;
    const bool climbing = rush.stage == RUSH_SCALING_SLASH;
    float height, velocity;
    if (climbing && f < 64) {
        height = ground.takeoff_y + 1.75f*imported_lift_pose(f);
        velocity = 1;
    } else {
        const float t = climbing ? f-64 : rush.stage == RUSH_JUMPING_SLASH ? f : lift_clock(f);
        const bool bash = rush.stage == RUSH_FALLING_BASH;
        const bool plunge = rush.stage == RUSH_PLUNGING_THRUST;
        /* A separate arc begins at the branch input, even on a late input.
         * Reach the chosen fraction of the lift's apex in 16/21 ticks. */
        const float apex_time = bash ? 21.0f : 16.0f;
        const float lift = (1.75f * scaling_height[46]) * (bash ? 0.4f : 0.2f);
        const float v = (bash || plunge) ? 2.0f * lift / apex_time : 0.0f;
        const float g = (bash || plunge) ? -v / apex_time : -0.225f;
        /* Increase downward speed only near the floor, after the initial swing. */
        float fall_t = climbing ? t : landing_clock(rush.stage,t);
        height = ground.takeoff_y + (climbing ? 1.75f*scaling_height[46] : 0.0f) + fall_t*(v + 0.5f*g*fall_t);
        velocity = v + g*fall_t;
    }
    /* A newly grounded actor can discard its vertical velocity on a slope.
     * Drive the authored height relative to takeoff, sample the actual GU floor
     * at the current horizontal position, and leave wall/contact handling to GU. */
    const float floor = read_float(player + PL_FLOOR_Y);
    const bool touched = velocity <= 0 && height <= floor+1;
    if (climbing && f<=64 && height>ground.takeoff_y)
        sample_air_heading(player);
    if (!climbing && ground.air_heading_locked && ground.air_heading_queued) {
        float span=turn_frames(rush.stage);
        face_heading(player, turn_pose(ground.stage_heading,ground.air_heading,f/span));
        if (f>=span) ground.air_heading_queued=false;
    }
    write_float(player + PL_POSITION + 4, height < floor || touched ? floor : height);

    write_float(player + PL_VELOCITY + 4, 0);
    write_float(player + PL_GRAVITY, 0);
    return touched;
}

/* The native horizontal collision solver stays in charge. A cancelled
 * vertical impulse must not strand the carrier waiting for a non-positive
 * velocity. Count elapsed simulation time, not render frames. */
static bool plunge_height(uintptr_t player)
{
    const float f=ground.frame;
    const float t=landing_clock(RUSH_PLUNGING_THRUST,lift_clock(f));
    const float v=1.75f*scaling_height[46]*.025f;
    const float height=ground.takeoff_y+t*(v-.5f*v*t/16);
    const float floor=read_float(player+PL_FLOOR_Y);
    const bool touched=t>=16 && height<=floor+1;
    if (ground.air_heading_queued) {
        float span=turn_frames(rush.stage);
        face_heading(player,turn_pose(ground.stage_heading,ground.air_heading,f/span));
        if (f>=span) ground.air_heading_queued=false;
    }
    write_float(player+PL_POSITION+4,height<floor||touched?floor:height);
    write_float(player+PL_VELOCITY+4,0);
    write_float(player+PL_GRAVITY,0);
    return touched;
}

/* The native horizontal collision solver stays in charge. A cancelled
 * vertical impulse must not strand the carrier waiting for a non-positive
 * velocity. Count elapsed simulation time, not render frames. */
static bool eject_touchdown(uintptr_t player)
{
    const float y = read_float(player+PL_POSITION+4);
    const float gap = y-read_float(player+PL_FLOOR_Y);
    const float vy = read_float(player+PL_VELOCITY+4);
    const float dt = read_float(player+PL_STEP);
    const float age = ground.frame-ground.launched_at;
    if (vy<=0 && gap<=2) return true;
    const float dy=y-ground.last_y;
    ground.last_y=y;
    if (dy<-.01f || dy>.01f) ground.blocked=0;
    else if (dt>0 && dt<=8) ground.blocked+=dt;
    if (age>=24 && (ground.blocked>=8 || vy>=0 || read_float(player+PL_GRAVITY)>=0)) {
        if (ground.blocked>=8 && gap>=-12 && gap<=12) {
            forge_log(1,"[valor-rush] eject near floor recovery age %u",(unsigned)age);
            write_float(player+PL_VELOCITY+4,0);
            return true;
        }
        if (!(vy < -1)) write_float(player+PL_VELOCITY+4,-2);
        write_float(player+PL_GRAVITY,-.41f);
    }
    return false;
}

static bool air_tick(uintptr_t player, RushInput pressed)
{
    const bool b_down = forge_input_isDown(BUTTON_B);
    const bool roll_pressed = b_down && !ground.b_down;
    ground.b_down = b_down;
    const unsigned gate = port_air() && rush.stage==RUSH_JUMPING_SLASH ? 9 :
        port_air() && rush.stage==RUSH_FALLING_BASH ? 22 : roll_gate(rush.stage);
    if (gate && roll_pressed && !ground.attached) {
        /* Only the last ten airborne ticks can carry into a landing. */
        ground.roll_until = ground.landed && ground.frame < gate ? gate + 8.0f : ground.frame + 10;
        ground.roll_aimed = stick_active(player);
        if (ground.roll_aimed) ground.roll_heading = stick_heading(player);
    }
    static const RushHitWindow scaling[] = {{38, 15}};
    static const RushHitWindow jumping[] = {{12, 1800}};
    /* Bash and plunge damage can stay active until floor contact. */
    static const RushHitWindow falling[] = {{40, 1800}, {0, 6}};
    bool touched = false;
    if (ground.air && !ground.attached) {
        if (rush.stage != RUSH_LATCH_AND_EJECT)
            touched = rush.imported ? update_rise_height(player) : plunge_height(player);
        else {
            touched = eject_touchdown(player);
            if (!touched && ground.frame-ground.launched_at>=120) {
                forge_log(1,"[valor-rush] eject timeout, returning to GU");
                for (unsigned i=0;i<3;i++) write_float(player+PL_VELOCITY+i*4,0);
                return false;
            }
        }
    }
    if (touched && ground.frame > 7) {
        ground.stage_age = 0;
        ground.landed = true;
        ground.roll_until = gate && ground.roll_until >= ground.frame ? gate+8.0f : -1.0f;
        /* Give the floor-contact pose one collision update with the same hit
         * instance. Opening a fresh packet here would double-hit the monster. */
        if (rush.stage != RUSH_JUMPING_SLASH && rush.stage != RUSH_PLUNGING_THRUST)
            close_hit(player);
        end_air(player);
        unsigned slot = 0;
        switch (rush.stage) {
        case RUSH_JUMPING_SLASH: slot = 153; break;
        case RUSH_FALLING_BASH: slot = 246; break;
        case RUSH_PLUNGING_THRUST: slot = 236; break;
        case RUSH_LATCH_AND_EJECT: slot = rush.timed ? 239 : 242; break;
        default: break;
        }
        if (!slot) {
            /* GU SnS backstep tail has a neutralising planted-foot recovery. */
            ((MotionRequest)NATIVE_MOTION)(player, 0, 5115, 0x81, 8.0f, 52.0f, 1.0f);
            write_float(player + PL_POSE_RATE, 1.0f);
            write_float(player + PL_MOTION_RATE, 1.0f);
            forge_log(1, "[valor-rush] native landing animation %x", read16(player + PL_MOTION));
            ground.frame=0;
            return true;
        }
        /* GU 0010:021 ends in 5153, 0010:048 lands in 5112 from frame 44.
         * Slot 246 mirrors 112 with shield sounds. Keep the shield packet under JR control. */
        const bool ice = rush.stage==RUSH_LATCH_AND_EJECT;
        const float blend = ice ? 8 : slot==153 ? 3 : 2;
        const float start = slot==246 ? 47 : 0;
        const float rate = ice ? 1 : landing_rate(rush.stage, start);
        ((MotionRequest)NATIVE_MOTION)(player, 0, 5000 + slot, 0x81, blend, start, rate);
        write_float(player + PL_POSE_RATE, rate);
        write_float(player + PL_MOTION_RATE, rate);
        forge_log(1, "[valor-rush] landing animation %x", read16(player + PL_MOTION));
        ground.frame = 0;
        if (rush.stage == RUSH_FALLING_BASH) {
            ground.hit = 1;
            const RushHitWindow landing[] = {{0, 0}, {0, 6}};
            hit_tick(player, landing);
        }
        return true;
    }
    if (ground.landed) {
        if (rush.stage == RUSH_JUMPING_SLASH || rush.stage == RUSH_PLUNGING_THRUST)
            close_hit(player);
        if (rush.stage == RUSH_FALLING_BASH) {
            const RushHitWindow landing[] = {{0, 0}, {0, 6}};
            hit_tick(player, landing);
        }
        const float pose_frame = read_float(player + PL_MOTION_FRAME);
        if (rush.stage >= RUSH_JUMPING_SLASH && rush.stage <= RUSH_LATCH_AND_EJECT) {
            /* GU command 0x13. Read mapped inputs and validate the equipped
             * art and gauge in GU, without enabling the normal weapon table. */
            if (gate && ground.frame >= gate &&
                ((unsigned (*)(uintptr_t))read32(read32(player)+0x630))(player) &&
                ((unsigned (*)(uintptr_t,uint16_t*,uint16_t*,uint16_t*))read32(read32(player)+0x354))(
                    player,&ground.art_type,&ground.art_action,&ground.art_flags)) {
                ground.art = true;
                return false;
            }
            if (ground.frame >= gate && ground.frame <= ground.roll_until) {
                ground.roll = true;
                return false;
            }
            if (ground.ready_blend_at >= 0) return ground.frame - ground.ready_blend_at < 6.0f;
            const float last = rush.stage == RUSH_JUMPING_SLASH ? 36.0f :
                               rush.stage == RUSH_PLUNGING_THRUST ? 122.0f :
                               rush.stage == RUSH_LATCH_AND_EJECT ? 76.0f : 128.0f;
            if (rush.stage != RUSH_LATCH_AND_EJECT) {
                float rate = landing_rate(rush.stage,pose_frame);
                write_float(player + PL_POSE_RATE,rate);
                write_float(player + PL_MOTION_RATE,rate);
            }
            if (pose_frame < last - .01f && !(read8(player + PL_MOTION_FLAGS) & 4)) return true;
            /* Eject is already upright. Let ready own the blend and input. */
            if (rush.stage == RUSH_LATCH_AND_EJECT) return false;
            ground.ready_blend_at = ground.frame;
            forge_log(1, "[valor-rush] recovery complete stage %u source frame %u", rush.stage, (unsigned)(pose_frame+.5f));
            ((MotionRequest)NATIVE_MOTION)(player, 0, 5001, 0x81, 6.0f, 0.0f, 1.0f);
            write_float(player + PL_POSE_RATE, 1.0f);
            write_float(player + PL_MOTION_RATE, 1.0f);
            return true;
        }
        /* End on the authored standing pose. Leave subsequent button handling
         * to GU's regular drawn-state dispatch, once control is restored. */
        return pose_frame < 68.0f && !(read8(player + PL_MOTION_FLAGS) & 4);
    }
    switch (rush.stage) {
    case RUSH_SCALING_SLASH:
        hit_tick(player, scaling);
        if (pressed && ground.frame >= 56)
            ground.air_queue = pressed;
        if (ground.frame >= 64 && ground.air_queue && rush_update(&rush, (RushEvent){
                .pressed = ground.air_queue, .window = RUSH_WINDOW_TIMED})) {
            sample_air_heading(player);
            ground.air_heading_locked = true;
            ground.takeoff_y = read_float(player + PL_POSITION + 4);
            begin_stage(player);
        }
        return ground.air;
    case RUSH_JUMPING_SLASH:
        hit_tick(player, jumping);
        return ground.air;
    case RUSH_FALLING_BASH:
        if (!ground.hit)
            hit_tick(player, falling);
        return ground.air;
    case RUSH_PLUNGING_THRUST: {
        if (own_collider(player))
            *(volatile uint32_t *)(player + PL_HIT_SHAPE) = plunge_shape(player);
        RushHitWindow windows[] = {{26, 1800}, {0, 1800}, {0, 1800}};
        if (!ground.hit || (plunge_contact && ground.hit < 3 && ground.frame >= plunge_next)) {
            close_hit(player);
            if (ground.hit) {
                plunge_contact = false;
                windows[ground.hit].first_frame = (unsigned)ground.frame;
            }
            hit_tick(player, windows);
        }
        return ground.air;
    }
    case RUSH_LATCH_AND_EJECT:
        return tick_latch(player);
    default:
        return false;
    }
}

static bool action_tick(uintptr_t player)
{
    if (!ground.began)
        begin_stage(player);
    else {
        const float dt = read_float(player + PL_STEP);
        if (dt > 0 && dt <= 8)
            ground.frame += dt;
    }
    const float dt=read_float(player+PL_STEP);
    if (dt>0 && dt<=8 && impact.life>0) impact.life-=dt;
    if (dt>0 && dt<=8 && cue_remaining>0) cue_remaining-=dt;
    cue_opacity=cue_remaining>=10?255:cue_remaining>0?(unsigned)(cue_remaining*25.5f):0;
    if (recovering) {
        if(dt>0 && dt<=8) recovery_age+=dt;
        if (rush.stage == RUSH_THRUST)
            return recovery_age < 8;
        return recovery_age < 3 && !held_buttons() && !forge_input_isDown(BUTTON_B) && (int16_t)read16(player+0x1410)<=49;
    }
    /* Ground timing comes from the evaluated motion, including hitstop. */
    if (rush.stage<=RUSH_THRUST) ground.frame=read_float(player+PL_MOTION_FRAME);
    const RushInput pressed = pressed_button();
    play_next_pose(player);
    if (rush.stage == RUSH_PLUNGING_THRUST) plunge_grip(player,read32(player+0x23a0));
    const RushGroundTiming *timing = rush_ground_timing(rush.stage);
    if (!timing)
        return air_tick(player, pressed);
    aim_ground(player, timing);
    if (rush.stage == RUSH_THRUST) {
        const bool can_branch = rush.branches.x != RUSH_BRANCH_NONE || rush.branches.a != RUSH_BRANCH_NONE;
        if (can_branch && !ground.thrust_target) {
            ground.thrust_target = contact_monster(player);
            if (ground.thrust_target) {
                ground.thrust_contact_frame = ground.frame;
                if (rush.branches.x == RUSH_BRANCH_LEGACY)
                    ground.point_valid = capture_anchor(player, ground.thrust_target);
                forge_log(1, "[valor-rush] thrust connected to %x", ground.thrust_target);
            }
        }
        hit_tick(player, timing->hits);
        if (ground.frame >= timing->attack_end || (read8(player + PL_MOTION_FLAGS) & 4))
            return false;
        if (ground.thrust_target) {
            if (!ground.thrust_queue &&
                ((pressed == RUSH_X && rush.branches.x == RUSH_BRANCH_GU) ||
                 (pressed == RUSH_A && rush.branches.a == RUSH_BRANCH_GU))) {
                ground.thrust_queue = pressed;
                forge_log(1, "[valor-rush] GU branch buffered at thrust frame %u", (unsigned)ground.frame);
            }
            const bool legacy = ground.frame < ground.thrust_contact_frame + RUSH_LEGACY_THRUST_WINDOW &&
                ((pressed == RUSH_X && rush.branches.x == RUSH_BRANCH_LEGACY) ||
                 (pressed == RUSH_A && rush.branches.a == RUSH_BRANCH_LEGACY));
            const RushInput branch = ground.thrust_queue ?
                (ground.frame >= RUSH_GU_THRUST_RELEASE ? ground.thrust_queue : RUSH_NO_INPUT) :
                (legacy ? pressed : RUSH_NO_INPUT);
            if (branch && monster_data(ground.thrust_target) && rush_update(&rush, (RushEvent){
                    .pressed = branch, .window = RUSH_WINDOW_TIMED, .thrust_hit_confirmed = true})) {
                forge_log(1, "[valor-rush] thrust confirmed branch %u at frame %u", branch, (unsigned)ground.frame);
                if (rush.stage == RUSH_GU_JUMPING_DOUBLE_SLASH || rush.stage == RUSH_GU_TRUE_ROUNDSLASH)
                    return false;
                begin_stage(player);
                if (!rush.imported && rush.stage == RUSH_SCALING_SLASH) {
                    ground.air_heading_queued=false;
                    ground.blocked_buttons=held_buttons();
                    write8(player+5,1);write8(player+6,0);
                    ((void (*)(uintptr_t,unsigned,unsigned,unsigned))0x483238)(player,0,0,2);
                } else if (rush.stage == RUSH_SCALING_SLASH) {
                    ground.takeoff_y = read_float(player + PL_POSITION + 4);
                    begin_air(player, 0.0f, 0.0f);
                } else
                    begin_latch(player);
            }
        }
        return true;
    }
    hit_tick(player, timing->hits);
    if (!ground.cue_played && ground.frame >= timing->cue && ground.frame < timing->timed_end) {
        ground.cue_played = true;
        flash_cue(player);
        forge_log(1, "[valor-rush] timing cue stage %u frame %u", rush.stage, (unsigned)ground.frame);
    }
    if (pressed == RUSH_X && ground.queued_at < 0)
        rush_ground_press(rush.stage, ground.frame, &ground.queued_at);
    if (ground.queued_at >= 0 && ground.frame >= ground.queued_at) {
        const RushWindow window = ground.queued_at == timing->timed_open ? RUSH_WINDOW_TIMED : RUSH_WINDOW_EARLY;
        rush_update(&rush, (RushEvent){.pressed = RUSH_X, .window = window});
        begin_stage(player);
        if (window == RUSH_WINDOW_TIMED) {
            forge_log(1, "[valor-rush] precision flash stage %u", rush.stage);
            if (play_cue(player, &precision_sound))
                forge_log(1, "[valor-rush] precision sound stage %u", rush.stage);
            precise_flash = true;
            cue_remaining = PRECISION_FLASH_FRAMES;
            cue_opacity = 255;
        }
        return true;
    }
    return ground.frame < timing->timed_end;
}
#endif

static void forget_actor(void)
{
#if defined(VALOR_RUSH_GROUND_TEST)
    if (actor && read8(actor + PL_ZONE) == zone)
    {
        close_hit(actor);
        end_air(actor);
        write_float(actor + PL_POSE_RATE, 1.0f);
        write_float(actor + PL_MOTION_RATE, 1.0f);
    }
    wake.n=wake.swing=0;
    impact.life=0;impact.stage=0;impact.visible=false;
    ground.began = false;
    ground.collider_open = false;
    ground.air = ground.landed = ground.attached = ground.launched = false;
    cue_opacity = 0;
    cue_visible=false;
#endif
    recovering=false;
    cue_remaining=0;
    actor = 0;
    bound = false;
    rush = (RushState){0};
}

static bool owns_carrier(uintptr_t player)
{
    return actor == player && read8(player + PL_ZONE) == zone &&
           read16(player + PL_ACTION_TYPE) == WEAPON_ACTION &&
           read16(player + PL_ACTION) == PRIVATE_ACTION;
}

/* GU owns the motion state, velocity, gravity, floor check and recovery.
 * Keep JR's action id between updates for scoped damage names and input routing. */
static unsigned native_flight(uintptr_t p, unsigned b, unsigned c, unsigned d)
{
    const float f=read_float(p+PL_MOTION_FRAME);
    ground.frame=f;
    /* III changes motion during ascent, X and XA wait for the crest. */
    if (rush.stage==RUSH_SCALING_SLASH) {
        const unsigned held=held_buttons();
        const float gap=read_float(p+PL_POSITION+4)-read_float(p+PL_FLOOR_Y);
        const bool allowed=rush_air_window(read8(p+5),read8(p+PL_AIR_MODE),gap,f);
        const RushInput key=rush_air_edge(held,ground.buttons,&ground.blocked_buttons,allowed);
        if (held & ~ground.buttons)
            forge_log(1,"[valor-rush] air input %u accepted %u pose %u gap %d",held,key,(unsigned)f,(int)gap);
        ground.buttons=held;
        if (key) ground.air_queue=key;
        if (stick_active(p)) sample_air_heading(p);
        if (read8(p+5)==2 && f>=(ground.air_queue==RUSH_A?77:96) && ground.air_queue &&
            rush_update(&rush,(RushEvent){.pressed=ground.air_queue,.window=RUSH_WINDOW_TIMED})) {
            forge_log(1,"[valor-rush] GU handoff stage %u pose %u height %d vy %d",rush.stage,(unsigned)f,(int)(read_float(p+PL_POSITION+4)-read_float(p+PL_FLOOR_Y)),(int)(read_float(p+PL_VELOCITY+4)*100));
            write8(p+5,0);write8(p+6,0);
            begin_stage(p);
            if (rush.stage==RUSH_PLUNGING_THRUST) {
                ground.takeoff_y=read_float(p+PL_POSITION+4);
                write8(p+PL_AIR_MODE,0);write8(p+PL_AIR_TAG,0);
                const bool queued=ground.air_heading_queued;
                begin_air(p,0,0);
                ground.air_heading_queued=queued;
                return 0;
            }
            /* X uses the 5150 copy with a Sword Dance trail. Resume after
             * native entry so GU does not replace it with the unmodified clip. */
            if (rush.stage==RUSH_JUMPING_SLASH) { write8(p+5,1); write8(p+PL_AIR_MODE,2); }
        }
    }
    const bool jump=rush.stage==RUSH_JUMPING_SLASH;
    const bool bash=rush.stage==RUSH_FALLING_BASH;
    unsigned action=jump?50:bash?32:30;
    if ((jump||bash) && ground.air_heading_queued) {
        float t=ground.frame/turn_frames(rush.stage);
        face_heading(p,turn_pose(ground.stage_heading,ground.air_heading,t));
        if(t>=1)ground.air_heading_queued=false;
    }
    uint16_t before=read16(p+PL_HIT_ID);
    write16(p+PL_ACTION,action);
    unsigned result=original_update(p,b,c,d);
    if (read16(p+PL_ACTION_TYPE)!=WEAPON_ACTION || read16(p+PL_ACTION)!=action) {
        forget_actor();
        return result;
    }
    if (read16(p+PL_HIT_ID)!=before) {
        uint8_t n;
        const RushHit *hits=rush_hits(rush,&n);
        if (ground.hit<n) {
            const RushHit *h=hits+ground.hit++;
            ground.attack_id=read16(p+PL_HIT_ID);
            ground.collider_open=true; ground.rumbled=false;
            write16(p+PL_HIT_MV,h->motion_value[rush.profile]);
            write8(p+PL_HIT_STUN,h->stun);
            if(jump||bash) write8(p+PL_HIT_MOUNT_INDEX,jump?2:0);
            forge_log(1,"[valor-rush] native stage %u part %u mv %u stun %u frame %u",rush.stage,ground.hit,h->motion_value[rush.profile],h->stun,(unsigned)f);
        }
    }
    if (read8(p+5)>=(jump||bash?2:4)) {
        forge_log(1,"[valor-rush] GU recovery action %u motion %x", action,read16(p+PL_MOTION));
        ground.collider_open=false;
        forget_actor();
    } else write16(p+PL_ACTION,PRIVATE_ACTION);
    return result;
}

static unsigned update(uintptr_t player, unsigned b, unsigned c, unsigned d)
{
    if (actor != player) {
        if (local_valor_sns(player)) {
            if (read16(player+PL_ACTION_TYPE)==WEAPON_ACTION && read16(player+PL_ACTION)==PRIVATE_ACTION) {
                forge_log(1,"[valor-rush] unowned carrier released");
                hop.player=0;
                write_float(player+PL_POSE_RATE,1);
                write_float(player+PL_MOTION_RATE,1);
                return original_request(player,1,0,0);
            }
            ++voice_ticks;
            load_cue(&timing_sound, "arc/forge/valor_rush_cue");
            load_cue(&precision_sound, "arc/forge/valor_rush_gp");
            const unsigned action=read16(player+PL_ACTION);
            if (read16(player+PL_ACTION_TYPE)==WEAPON_ACTION && (action==VALOR_BACKHOP || action==VALOR_BACKHOP_ALT)) {
                const unsigned held=held_buttons();
                if(hop.player!=player) {
                    hop.player=player;
                    hop.queued=false;
                    hop.buttons=held;
                    hop.neutral_heading=read16(player+0xfec);
                }
                if (read8(player+6)==1) hop.neutral_heading=read16(player+0x14a0);
                if (held==1 && !(hop.buttons&1)) {
                    hop.queued=true;
                    hop.stick=((int16_t)read16(player+0x1410)>49);
                    hop.heading=hop.stick ?
                        ((unsigned (*)(uintptr_t))0x47f5d0)(player) : hop.neutral_heading;
                } else if ((held&2) && !(hop.buttons&2)) hop.queued=false;
                hop.buttons=held;
            } else hop.player=0;
        }
        return original_update(player,b,c,d);
    }
    if (!local_valor_sns(player) || !owns_carrier(player)) {
        forget_actor();
        return original_update(player, b, c, d);
    }
#if defined(VALOR_RUSH_GROUND_TEST)
    const float step=read_float(player+PL_STEP);
    if (step>0 && step<=8) {
        ground.stage_age+=step;
        ground.no_step=0;
    } else ++ground.no_step;
    /* Even if a motion never advances, release only our own action. */
    if (ground.stage_age>240 || ground.no_step>360 ||
        (ground.landed && rush.stage==RUSH_LATCH_AND_EJECT && ground.stage_age>110)) {
        forge_log(1,"[valor-rush] carrier timeout stage %u motion %x",rush.stage,read16(player+PL_MOTION));
        if (ground.air) for (unsigned i=0;i<3;i++) write_float(player+PL_VELOCITY+i*4,0);
        forget_actor();
        return original_request(player,1,0,0);
    }
    if (!rush.imported && rush.stage>=RUSH_SCALING_SLASH && rush.stage<=RUSH_FALLING_BASH)
        return native_flight(player,b,c,d);
    if (!action_tick(player)) {
        if (rush.stage == RUSH_GU_JUMPING_DOUBLE_SLASH || rush.stage == RUSH_GU_TRUE_ROUNDSLASH) {
            const bool jumping = rush.stage == RUSH_GU_JUMPING_DOUBLE_SLASH;
            if (jumping && stick_active(player))
                face_heading(player, stick_heading(player));
            forget_actor();
            /* The native actions own their motion, hit data and command tables. */
            return original_request(player, WEAPON_ACTION,
                                    jumping ? ADEPT_JUMPING_DOUBLE_SLASH : VALOR_TRUE_ROUNDSLASH,
                                    jumping ? ADEPT_COUNTER_PARAM : VALOR_ATTACK_PARAM);
        }
        if (ground.landed && rush.stage >= RUSH_JUMPING_SLASH && rush.stage <= RUSH_LATCH_AND_EJECT) {
            if (ground.art) {
                forge_log(1,"[valor-rush] art stage %u elapsed %u type %x action %u flags %x",rush.stage,
                    (unsigned)ground.frame,ground.art_type,ground.art_action,ground.art_flags);
                ((void (*)(uintptr_t))read32(read32(player)+0x358))(player);
                forget_actor();
                return original_request(player,ground.art_type,ground.art_action,ground.art_flags|0x40);
            }
            if (rush.stage != RUSH_LATCH_AND_EJECT || ground.roll) discard_buffered_attacks(player);
            const bool roll = ground.roll;
            if (roll && stick_active(player)) face_heading(player, stick_heading(player));
            else if (roll && ground.roll_aimed) face_heading(player, ground.roll_heading);
            forge_log(1, "[valor-rush] %s stage %u frame %u elapsed %u", roll ? "roll" : "stood",
                      rush.stage, (unsigned)read_float(player + PL_MOTION_FRAME), (unsigned)(ground.frame + .5f));
            forget_actor();
            return original_request(player, 1, roll ? 6 : 0, 0);
        }
        if (!recovering && !ground.air) {
            close_hit(player);
            recovering=true;
            recovery_age=0;
            /* Native drawn ready pose. Blend before handing the controls back. */
            ((MotionRequest)NATIVE_MOTION)(player,0,(read8(player+0x2749)&1)?5001:1,0x81,10.0f,0,1);
            if (rush.stage == RUSH_THRUST)
                forge_log(1, "[valor-rush] thrust recovery at frame %u", (unsigned)ground.frame);
            write_float(player+PL_POSE_RATE,1);
            write_float(player+PL_MOTION_RATE,1);
            return 0;
        }
        if (rush.stage == RUSH_THRUST)
            discard_buffered_attacks(player);
        forget_actor();
        return original_request(player, 1, 0, 0);
    }
#else
    if (!bound) {
        ((void (*)(uintptr_t, unsigned, unsigned, unsigned))NATIVE_MOTION_PREPARE)(player, 0, 0, 0);
        ((MotionRequest)NATIVE_MOTION)(player, 0, VALOR_RUSH_TEST_MOTION, 0x81, 4.0f, 0.0f, 1.0f);
        bound = true;
        forge_log(1, "[valor-rush] carrier animation %x", read16(player + PL_MOTION));
    }
    if ((read8(player + PL_MOTION_FLAGS) & 4) || forge_input_isDown(BUTTON_B)) {
        forget_actor();
        return original_request(player, 1, 0, 0);
    }
#endif
    return 0;
}
#endif

static unsigned request(uintptr_t player, unsigned type, unsigned action, unsigned flags)
{
#if defined(VALOR_RUSH_BIND_TEST) || defined(VALOR_RUSH_GROUND_TEST)
#if defined(VALOR_RUSH_GROUND_TEST)
    if (landing_input.player == player) {
        sample_landing_input(player, false);
        if (landing_input.player == player && type == WEAPON_ACTION)
            return 0;
    }
#endif
    if (actor == player && owns_carrier(player)) {
        /* Native damage, falling, area changes and other interrupts take precedence. */
        if (type == WEAPON_ACTION)
            return 0;
        forget_actor();
    }
#endif
    if (hop.player==player && local_valor_sns(player) && type==WEAPON_ACTION &&
        read16(player+PL_ACTION_TYPE)==WEAPON_ACTION && read32(player+PL_COMMAND_TABLE_ID)==VALOR_BACKHOP_TABLE &&
        (action==VALOR_BACKHOP_X || action==VALOR_RETURN)) {
        if (hop.queued) {
            const unsigned heading=hop.stick?hop.heading:hop.neutral_heading;
            hop.player=0;
            /* A quest teardown can skip the final update. Drop stale state
             * without dereferencing a former hunter or monster pointer. */
#if defined(VALOR_RUSH_GROUND_TEST)
            if (ground.began || ground.air || recovering)
                forge_log(1,"[valor-rush] stale carrier reset at backhop");
            ground=(RushCarrier){0};
            landing_input.player=0;
            plunge_contact=false;
            wake.n=wake.swing=0;
            impact.life=0;impact.stage=0;impact.visible=false;
            cue_visible=false;cue_opacity=0;cue_remaining=0;
            recovery_age=0;
#endif
            recovering=false;
            actor=player;
            zone=read8(player+PL_ZONE);
            bound=false;
            const RushProfile profile = rush_selected_profile();
            rush_start(&rush, profile, rush_selected_branches());
            rush.imported = rush_selected_port();
            ground.buttons=held_buttons()|1;
            *(volatile uint32_t *)(player+0xfec)=heading;
            *(volatile uint32_t *)(player+0x14a0)=heading;
            forge_log(1,"[valor-rush] backhop X heading %u native branch %u",heading,action);
            return original_request(player,WEAPON_ACTION,PRIVATE_ACTION,flags);
        }
    }
    return original_request(player, type, action, flags);
}

#if defined(VALOR_RUSH_GROUND_TEST)
static void draw_flash_layer(void *list, ImVec2 center, float width, float height,
                             unsigned cols, unsigned rows, const FlashSpan *spans,
                             unsigned count, unsigned color, unsigned opacity)
{
    float dx = width / cols, dy = height / rows;
    const float left = center.x - width / 2, top = center.y - height / 2;
    for (unsigned i = 0; i < count; ++i) {
        const FlashSpan s = spans[i];
        const float x = left + dx*s.x, y = top + dy*s.y, end = left + dx*s.end;
        const unsigned alpha = opacity * s.alpha / 255;
        if (alpha)
            ImDrawList_AddQuadFilled(list, (ImVec2){x,y}, (ImVec2){end,y},
                (ImVec2){end,y+dy}, (ImVec2){x,y+dy}, (alpha<<24) | color);
    }
}
#define LAYER(n,w,h,cols,rows,tint,alpha) draw_flash_layer(list,c,w,h,cols,rows,n##_spans, \
    sizeof(n##_spans)/sizeof(*n##_spans),tint,alpha)

/* A narrow tapered glint through the same projected point as the timing cue. */
static void draw_precision_glint(void *list, ImVec2 c, float reach, float width, unsigned color)
{
    const float tilt = .22f;
    ImDrawList_AddQuadFilled(list, (ImVec2){c.x-reach, c.y+tilt*reach},
        (ImVec2){c.x-tilt*width, c.y-width}, (ImVec2){c.x+reach,c.y-tilt*reach},
        (ImVec2){c.x+tilt*width,c.y+width}, color);
}
/* Brief contact rays projected from the actual GU hit point. */
static void draw_impact(void) {
    if (!impact.visible || impact.life<=0 || !actor) return;
    const ImGuiViewport *v=igGetMainViewport();
    if(!v || v->size.y<200) return;
    void *list=igGetForegroundDrawList_Nil();
    const ImVec2 c={v->pos.x+(1+impact.x)*.5f*v->size.x,v->pos.y+(1-impact.y)*.5f*v->size.y};
    const float fade=impact.life/9.f;
    const float r=v->size.y*impact.size*(impact.shield?.088f:.074f);
    const unsigned col=impact.shield?0x428dff:0xffdc82;
    static const float dirs[][2]={{1,.16f},{-.92f,-.22f},{.35f,-.92f},{-.3f,.96f},{.74f,.68f},{-.63f,-.77f},{-.8f,.58f},{.8f,-.6f}};
    for (unsigned i=0;i<8;++i) {
        float dx=dirs[i][0],dy=dirs[i][1];
        if (impact.plunge) dx*=.52f;
        const float a=r*(1-fade)*.55f;
        const float b=a+r*(.35f+.65f*fade)*(i<4?1.f:.6f);
        const float w=r*fade*(impact.shield?.067f:.038f);
        const float m=a+(b-a)*.22f;
        ImDrawList_AddQuadFilled(list,(ImVec2){c.x+a*dx,c.y+a*dy},(ImVec2){c.x+m*dx-dy*w,c.y+m*dy+dx*w},
            (ImVec2){c.x+b*dx,c.y+b*dy},(ImVec2){c.x+m*dx+dy*w,c.y+m*dy-dx*w},((unsigned)(224*fade)<<24)|col);
    }
    draw_precision_glint(list,c,r*fade*.86f,r*.048f*fade,((unsigned)(250*fade)<<24)|0xffffff);
    ImDrawList_AddCircleFilled(list,c,r*.13f*fade,((unsigned)(240*fade)<<24)|0xffffff,12);
}
void forge_onImGuiFreeRender(void)
{
    if (port_air()) { draw_blade(); draw_impact(); }
    const unsigned opacity = cue_opacity;
    if (!opacity)
        return;
    const ImGuiViewport *view = igGetMainViewport();
    if (!view || view->size.y < 200 )
        return;
    const ImVec2 c = {view->pos.x + (cue_visible?(1+cue_x)*0.5f:0.50f)*view->size.x,
                      view->pos.y + (cue_visible?(1-cue_y)*0.5f:0.53f)*view->size.y};
    const float r = view->size.y * 0.18f;
    void *list = igGetForegroundDrawList_Nil();
    if (precise_flash) {
        if (!cue_visible) return;
        const float age = PRECISION_FLASH_FRAMES - cue_remaining;
        /* The core and ray share a single half-second envelope and center. */
        const float peak = age < 2.f ? .84f + .08f*age : 1.f;
        const float tail = age <= 9.f ? 1.f : cue_remaining / (PRECISION_FLASH_FRAMES - 9.f);
        const float pulse = peak * tail;
        const float reach = r * (.80f + .32f*pulse);
        const unsigned alpha = (unsigned)(232.f * pulse);
        const unsigned white = 0xffffff;
        LAYER(halo,r*.56f,r*.56f,40,40,white,alpha/3);
        LAYER(glow,r*.43f,r*.43f,24,24,white,alpha/2);
        draw_precision_glint(list,c,reach,r*.019f,(alpha<<24) | white);
        draw_precision_glint(list,c,reach*.67f,r*.007f,(alpha<<24) | white);
        LAYER(burst,r*.34f,r*.34f,48,48,white,alpha);
    } else {
        LAYER(burst,r*1.3f,r*1.3f,48,48,0x3224ff,opacity);
        LAYER(streak,r*1.55f,r*.14f,48,8,0x9292ff,opacity);
        LAYER(burst,r*.50f,r*.50f,48,48,0xe5ddff,opacity);
    }
}
#endif

void forge_onLoad(ForgeInfo *info)
{
    const char name[] = "Valor Perfect Rush";
    info->major = 1;
    info->minor = 6;
    info->patch = 0;
    for (unsigned i = 0; i < sizeof name; ++i)
        info->name[i] = name[i];
}

void forge_onInit(void)
{
    if (forge_mem_getMainTextAddr() != 0x200000 ||
        read32(SNS_VTABLE + REQUEST_SLOT) != NATIVE_REQUEST ||
        read32(SNS_VTABLE + UPDATE_SLOT) != NATIVE_UPDATE) {
        forge_log(2, "[valor-rush] incompatible or occupied Sword and Shield action table");
        return;
    }
    original_request = (ActionRequest)NATIVE_REQUEST;
#if defined(VALOR_RUSH_GROUND_TEST)
    forge_hook_create((void *)0x5078b8,(void *)placement,(void **)&original_placement);
    forge_hook_create((void *)0x221a90, (void *)sample_camera, (void **)&original_camera);
    forge_hook_create((void *)NATIVE_MONSTER_DAMAGE, (void *)monster_damage, (void **)&original_monster_damage);
    forge_hook_create((void *)NATIVE_MOUNT_BUILDUP, (void *)mount_buildup, (void **)&original_mount_buildup);
    forge_hook_create((void *)NATIVE_FLOOR_UPDATE, (void *)floor_update, (void **)&original_floor);
    if (!original_placement || !original_camera || !original_monster_damage || !original_mount_buildup || !original_floor)
        return;
#endif
#if defined(VALOR_RUSH_BIND_TEST) || defined(VALOR_RUSH_GROUND_TEST)
    original_update = (ActionUpdate)NATIVE_UPDATE;
    ActionUpdate update_entry = update;
    update_patch = forge_patch_create(SNS_VTABLE + UPDATE_SLOT, &update_entry, sizeof update_entry, true);
    if (!update_patch.enabled) {
        if (update_patch.address) forge_patch_destroy(&update_patch);
        return;
    }
#endif
    ActionRequest request_entry = request;
    request_patch = forge_patch_create(SNS_VTABLE + REQUEST_SLOT, &request_entry, sizeof request_entry, true);
    if (!request_patch.enabled) {
        if (request_patch.address) forge_patch_destroy(&request_patch);
#if defined(VALOR_RUSH_BIND_TEST) || defined(VALOR_RUSH_GROUND_TEST)
        forge_patch_disable(&update_patch);
        forge_patch_destroy(&update_patch);
#endif
        return;
    }
    forge_log(1, "[valor-rush] Sword and Shield entry ready");
}
