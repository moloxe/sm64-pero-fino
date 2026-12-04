#ifndef INK_SYSTEM_H
#define INK_SYSTEM_H

#include <PR/ultratypes.h>
#include <PR/gbi.h>
#include "types.h"

#define MAX_INK_PLAYERS      1
#define MAX_INK_TEAMS        4
#define MAX_INK_SPLATS       1536
#define MAX_INK_PROJECTILES  160
#define MAX_INK_DROPLETS     80
#define INK_SPLAT_SEGMENTS   10

typedef enum {
    INK_WEAPON_BLASTER_MK1 = 0,
    INK_WEAPON_COUNT
} InkWeaponId;

typedef enum {
    INK_SURF_FLOOR = 0,
    INK_SURF_WALL  = 1,
    INK_SURF_CEIL  = 2,
} InkSurfaceKind;

typedef struct {
    u8 r;
    u8 g;
    u8 b;
} InkColorRGB;

typedef struct {
    InkColorRGB main;
    InkColorRGB highlight;
    InkColorRGB dark;
} InkTeamPalette;

typedef struct {
    u8 id;
    const char *name;
    s16 fireCooldownFrames;
    f32 projectileSpeed;
    f32 gravity;
    f32 spreadAngleRad;
    f32 splatRadius;
    f32 dripRadius;
    s16 dripIntervalFrames;
    s16 maxLifetimeFrames;
    f32 inkCostPerShot;
} InkWeaponDef;

typedef struct {
    Vec3f pos;
    Vec3f normal;
    f32 radius;
    u8 active;
    u8 teamId;
    u8 ownerId;
    u8 surfaceKind;
    u8 shapeSeed;
    s16 age;
    s16 nextInCell;
    s16 cellIndex;
    Vtx verts[INK_SPLAT_SEGMENTS + 1];
} InkSplat;

typedef struct {
    Vec3f pos;
    Vec3f vel;
    f32 radius;
    u8 active;
    u8 teamId;
    u8 ownerId;
    u8 weaponId;
    s16 age;
    s16 maxLifetime;
    s16 dripInterval;
} InkProjectile;

typedef struct {
    Vec3f pos;
    Vec3f vel;
    f32 scale;
    u8 active;
    u8 teamId;
    s16 age;
    s16 maxAge;
} InkDroplet;

typedef struct {
    u8 playerId;
    u8 teamId;
    u8 weaponId;
    u8 isAiming;
    u8 isFiring;
    u8 isSubmerged;
    u8 onInkFloor;
    s16 fireCooldown;
    s16 recoilTimer;
    f32 aimBlend;
    s16 aimYaw;
    s16 aimPitch;
    s16 gunYaw;
    s16 gunPitch;
    u8 hasRightHandPos;
    Vec3f rightHandPos;
    Vec3f muzzlePos;
    Vec3f aimTarget;
    Vec3f wallNormal;
    f32 wallSwimSpeed;
    f32 inkTank;
} InkPlayerState;

extern InkSplat gInkSplats[MAX_INK_SPLATS];
extern InkProjectile gInkProjectiles[MAX_INK_PROJECTILES];
extern InkDroplet gInkDroplets[MAX_INK_DROPLETS];
extern InkPlayerState gInkPlayers[MAX_INK_PLAYERS];
extern const InkTeamPalette gInkTeamPalettes[MAX_INK_TEAMS];

void ink_system_reset(void);
void ink_system_update(void);

InkPlayerState *ink_get_player_state(struct MarioState *m);
void ink_set_right_hand_world_pos(struct MarioState *m, Vec3f worldPos);
void ink_player_update_inputs(struct MarioState *m);
void ink_player_update(struct MarioState *m);
s32 ink_player_is_aiming(struct MarioState *m);
f32 ink_player_get_aim_blend(struct MarioState *m);

s32 ink_player_try_enter_swim(struct MarioState *m);
s32 ink_player_try_enter_wall_swim(struct MarioState *m, struct Surface *wall);
s32 act_ink_swim_ground(struct MarioState *m);
s32 act_ink_swim_wall(struct MarioState *m);

s32 ink_query_floor(Vec3f pos, u8 teamId);
s32 ink_query_wall(Vec3f pos, Vec3f wallNormal, u8 teamId);
void ink_stamp_splat(Vec3f pos, Vec3f normal, f32 radius, u8 teamId, u8 ownerId);

void ink_render_world(void);
void ink_render_hud(void);

#endif // INK_SYSTEM_H
