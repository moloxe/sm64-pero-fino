#include <math.h>
#include <string.h>
#include <PR/ultratypes.h>

#include "sm64.h"
#include "area.h"
#include "audio/external.h"
#include "camera.h"
#include "engine/math_util.h"
#include "engine/surface_collision.h"
#include "game_init.h"
#include "ink_system.h"
#include "interaction.h"
#include "level_update.h"
#include "mario.h"
#include "mario_actions_moving.h"
#include "mario_step.h"
#include "object_list_processor.h"
#include "surface_terrains.h"
#include "pc/controller/controller_mouse.h"

#define INK_GRID_DIM       32
#define INK_GRID_CELLS     (INK_GRID_DIM * INK_GRID_DIM)
#define INK_WORLD_HALF     ((f32) LEVEL_BOUNDARY_MAX)
#define INK_CELL_SIZE      ((INK_WORLD_HALF * 2.0f) / (f32) INK_GRID_DIM)

#define INK_SWIM_MAX_SPEED        54.0f
#define INK_SWIM_ACCEL             6.0f
#define INK_WALL_CLIMB_SPEED      36.0f
#define INK_WALL_STRAFE_SPEED     26.0f
#define INK_WALL_SLIDE_DOWN_SPEED  1.5f
#define INK_WALL_STANDOFF         28.0f

InkSplat gInkSplats[MAX_INK_SPLATS];
InkProjectile gInkProjectiles[MAX_INK_PROJECTILES];
InkDroplet gInkDroplets[MAX_INK_DROPLETS];
InkPlayerState gInkPlayers[MAX_INK_PLAYERS];

static s16 sGridHeads[INK_GRID_CELLS];
static s16 sNextSplatSlot = 0;
static s16 sNextProjSlot = 0;
static s16 sNextDropletSlot = 0;
static u32 sInkRngState = 0x13572468u;
static u8 sPrevLeftMouseDown[MAX_INK_PLAYERS];

const InkTeamPalette gInkTeamPalettes[MAX_INK_TEAMS] = {
    // Team 0: Electric Cyan
    {
        .main      = {   0, 212, 255 },
        .highlight = { 145, 246, 255 },
        .dark      = {   0, 128, 204 },
    },
    // Team 1: Neon Magenta
    {
        .main      = { 255,  46, 150 },
        .highlight = { 255, 165, 214 },
        .dark      = { 188,  14,  98 },
    },
    // Team 2: Lime Green
    {
        .main      = { 128, 240,  32 },
        .highlight = { 210, 255, 148 },
        .dark      = {  64, 164,  10 },
    },
    // Team 3: Solar Orange
    {
        .main      = { 255, 132,  16 },
        .highlight = { 255, 210, 128 },
        .dark      = { 196,  72,   0 },
    },
};

static const InkWeaponDef sInkWeapons[INK_WEAPON_COUNT] = {
    [INK_WEAPON_BLASTER_MK1] = {
        .id                 = INK_WEAPON_BLASTER_MK1,
        .name               = "Ink Blaster Mk.1",
        .fireCooldownFrames = 3,
        .projectileSpeed    = 148.0f,
        .gravity            = 1.45f,
        .spreadAngleRad     = 0.022f,
        .splatRadius        = 165.0f,
        .dripRadius         = 110.0f,
        .dripIntervalFrames = 2,
        .maxLifetimeFrames  = 75,
        .inkCostPerShot     = 0.0f,
    },
};

static u32 ink_rand(void) {
    sInkRngState = sInkRngState * 1664525u + 1013904223u;
    return sInkRngState;
}

static f32 ink_rand_float(f32 minVal, f32 maxVal) {
    f32 t = (f32) ((ink_rand() >> 8) & 0xFFFF) / 65535.0f;
    return minVal + t * (maxVal - minVal);
}

static s16 ink_clamp_s16(f32 val) {
    if (val > 32760.0f) {
        return 32760;
    }
    if (val < -32760.0f) {
        return -32760;
    }
    return (s16) val;
}

static s32 ink_grid_cell_from_xz(f32 x, f32 z) {
    s32 cx = (s32) ((x + INK_WORLD_HALF) / INK_CELL_SIZE);
    s32 cz = (s32) ((z + INK_WORLD_HALF) / INK_CELL_SIZE);
    if (cx < 0) cx = 0;
    if (cx >= INK_GRID_DIM) cx = INK_GRID_DIM - 1;
    if (cz < 0) cz = 0;
    if (cz >= INK_GRID_DIM) cz = INK_GRID_DIM - 1;
    return cz * INK_GRID_DIM + cx;
}

static void ink_grid_remove_splat(s16 slot) {
    InkSplat *splat = &gInkSplats[slot];
    s16 cell = splat->cellIndex;
    s16 prev = -1;
    s16 cur;

    if (cell < 0 || cell >= INK_GRID_CELLS) {
        return;
    }

    cur = sGridHeads[cell];
    while (cur != -1) {
        if (cur == slot) {
            if (prev == -1) {
                sGridHeads[cell] = splat->nextInCell;
            } else {
                gInkSplats[prev].nextInCell = splat->nextInCell;
            }
            break;
        }
        prev = cur;
        cur = gInkSplats[cur].nextInCell;
    }

    splat->nextInCell = -1;
    splat->cellIndex = -1;
}

static void ink_grid_insert_splat(s16 slot) {
    InkSplat *splat = &gInkSplats[slot];
    s16 cell = (s16) ink_grid_cell_from_xz(splat->pos[0], splat->pos[2]);

    splat->cellIndex = cell;
    splat->nextInCell = sGridHeads[cell];
    sGridHeads[cell] = slot;
}

static s32 ink_surface_is_paintable(struct Surface *surf, Vec3f hitPos) {
    f32 waterLevel;

    if (surf == NULL) {
        return FALSE;
    }

    switch (surf->type) {
        case SURFACE_DEATH_PLANE:
        case SURFACE_BURNING:
        case SURFACE_VERTICAL_WIND:
        case SURFACE_INSTANT_QUICKSAND:
        case SURFACE_INSTANT_MOVING_QUICKSAND:
        case SURFACE_DEEP_QUICKSAND:
        case SURFACE_DEEP_MOVING_QUICKSAND:
            return FALSE;
        default:
            break;
    }

    waterLevel = find_water_level(hitPos[0], hitPos[2]);
    if (waterLevel > -10000.0f && hitPos[1] <= waterLevel + 8.0f) {
        return FALSE;
    }

    return TRUE;
}

static void ink_spawn_droplets(Vec3f pos, Vec3f normal, u8 teamId, s32 count, f32 speed) {
    s32 i;
    Vec3f uAxis, vAxis, refUp;

    if (fabsf(normal[1]) < 0.9f) {
        vec3f_set(refUp, 0.0f, 1.0f, 0.0f);
    } else {
        vec3f_set(refUp, 0.0f, 0.0f, 1.0f);
    }
    vec3f_cross(uAxis, refUp, normal);
    vec3f_normalize(uAxis);
    vec3f_cross(vAxis, normal, uAxis);
    vec3f_normalize(vAxis);

    for (i = 0; i < count; i++) {
        InkDroplet *d = &gInkDroplets[sNextDropletSlot];
        f32 ang = ink_rand_float(0.0f, 6.283185f);
        f32 spread = ink_rand_float(0.35f, 1.0f) * speed;
        f32 lift = ink_rand_float(0.4f, 1.1f) * speed;

        sNextDropletSlot = (sNextDropletSlot + 1) % MAX_INK_DROPLETS;
        d->active = TRUE;
        d->teamId = teamId;
        d->age = 0;
        d->maxAge = 10 + (s16) (ink_rand() % 6);
        d->scale = ink_rand_float(0.65f, 1.25f);

        d->pos[0] = pos[0] + normal[0] * 6.0f;
        d->pos[1] = pos[1] + normal[1] * 6.0f;
        d->pos[2] = pos[2] + normal[2] * 6.0f;

        d->vel[0] = normal[0] * lift + (uAxis[0] * cosf(ang) + vAxis[0] * sinf(ang)) * spread;
        d->vel[1] = normal[1] * lift + (uAxis[1] * cosf(ang) + vAxis[1] * sinf(ang)) * spread;
        d->vel[2] = normal[2] * lift + (uAxis[2] * cosf(ang) + vAxis[2] * sinf(ang)) * spread;
    }
}

static void ink_set_vtx(Vtx *v, Vec3f pos, u8 r, u8 g, u8 b) {
    v->v.ob[0] = ink_clamp_s16(pos[0]);
    v->v.ob[1] = ink_clamp_s16(pos[1]);
    v->v.ob[2] = ink_clamp_s16(pos[2]);
    v->v.flag = 0;
    v->v.tc[0] = 0;
    v->v.tc[1] = 0;
    v->v.cn[0] = r;
    v->v.cn[1] = g;
    v->v.cn[2] = b;
    v->v.cn[3] = 255;
}

static void ink_conform_splat_vertices(InkSplat *splat) {
    Vec3f refUp, uAxis, vAxis;
    Vec3f rayDir;
    const InkTeamPalette *pal = &gInkTeamPalettes[splat->teamId % MAX_INK_TEAMS];
    Vec3f centerPos;
    s32 i;

    if (fabsf(splat->normal[1]) < 0.9f) {
        vec3f_set(refUp, 0.0f, 1.0f, 0.0f);
    } else {
        vec3f_set(refUp, 0.0f, 0.0f, 1.0f);
    }

    vec3f_cross(uAxis, refUp, splat->normal);
    vec3f_normalize(uAxis);
    vec3f_cross(vAxis, splat->normal, uAxis);
    vec3f_normalize(vAxis);

    centerPos[0] = splat->pos[0] + splat->normal[0] * 1.8f;
    centerPos[1] = splat->pos[1] + splat->normal[1] * 1.8f;
    centerPos[2] = splat->pos[2] + splat->normal[2] * 1.8f;

    ink_set_vtx(&splat->verts[0], centerPos, pal->highlight.r, pal->highlight.g, pal->highlight.b);

    vec3f_set(rayDir, -splat->normal[0] * 96.0f, -splat->normal[1] * 96.0f, -splat->normal[2] * 96.0f);

    for (i = 0; i < INK_SPLAT_SEGMENTS; i++) {
        f32 baseAngle = ((f32) i / (f32) INK_SPLAT_SEGMENTS) * 6.283185f;
        f32 seedPhase = (f32) splat->shapeSeed * 0.245f;
        f32 lobe = 0.86f + 0.16f * sinf(baseAngle * 3.0f + seedPhase)
                 + 0.08f * cosf(baseAngle * 5.0f - seedPhase);
        f32 dirU = cosf(baseAngle);
        f32 dirV = sinf(baseAngle);
        f32 targetR = splat->radius * lobe;
        f32 loR = 10.0f;
        f32 hiR = targetR;
        Vec3f bestPos;
        s32 step;
        u8 r, g, b;

        bestPos[0] = centerPos[0] + (uAxis[0] * dirU + vAxis[0] * dirV) * loR;
        bestPos[1] = centerPos[1] + (uAxis[1] * dirU + vAxis[1] * dirV) * loR;
        bestPos[2] = centerPos[2] + (uAxis[2] * dirU + vAxis[2] * dirV) * loR;

        // Probe the target perimeter point and binary-clamp inward if the vertex overhangs a cliff/corner.
        for (step = 0; step < 3; step++) {
            f32 testR = (step == 0) ? hiR : 0.5f * (loR + hiR);
            Vec3f probeOrig, hitPos;
            struct Surface *hitSurf = NULL;

            probeOrig[0] = splat->pos[0] + (uAxis[0] * dirU + vAxis[0] * dirV) * testR + splat->normal[0] * 40.0f;
            probeOrig[1] = splat->pos[1] + (uAxis[1] * dirU + vAxis[1] * dirV) * testR + splat->normal[1] * 40.0f;
            probeOrig[2] = splat->pos[2] + (uAxis[2] * dirU + vAxis[2] * dirV) * testR + splat->normal[2] * 40.0f;

            find_surface_on_ray(probeOrig, rayDir, &hitSurf, hitPos);
            if (hitSurf != NULL) {
                f32 dotN = hitSurf->normal.x * splat->normal[0]
                         + hitSurf->normal.y * splat->normal[1]
                         + hitSurf->normal.z * splat->normal[2];
                if (dotN > 0.55f) {
                    bestPos[0] = hitPos[0] + hitSurf->normal.x * 1.8f;
                    bestPos[1] = hitPos[1] + hitSurf->normal.y * 1.8f;
                    bestPos[2] = hitPos[2] + hitSurf->normal.z * 1.8f;
                    if (step == 0) {
                        break;
                    }
                    loR = testR;
                    continue;
                }
            }
            hiR = testR;
        }

        if (i & 1) {
            r = pal->main.r;
            g = pal->main.g;
            b = pal->main.b;
        } else {
            r = pal->dark.r;
            g = pal->dark.g;
            b = pal->dark.b;
        }
        ink_set_vtx(&splat->verts[i + 1], bestPos, r, g, b);
    }
}

void ink_stamp_splat(Vec3f pos, Vec3f normal, f32 radius, u8 teamId, u8 ownerId) {
    Vec3f n;
    s32 cx, cz, dx, dz;
    s16 overwriteSlot = -1;
    s16 targetSlot;
    InkSplat *splat;
    u8 surfKind;

    vec3f_copy(n, normal);
    vec3f_normalize(n);

    if (n[1] > 0.55f) {
        surfKind = INK_SURF_FLOOR;
    } else if (n[1] < -0.55f) {
        surfKind = INK_SURF_CEIL;
    } else {
        surfKind = INK_SURF_WALL;
    }

    // Reuse a nearby splat in the spatial cell to avoid ring-buffer churn when spraying one spot.
    cx = (s32) ((pos[0] + INK_WORLD_HALF) / INK_CELL_SIZE);
    cz = (s32) ((pos[2] + INK_WORLD_HALF) / INK_CELL_SIZE);
    for (dz = -1; dz <= 1 && overwriteSlot == -1; dz++) {
        for (dx = -1; dx <= 1 && overwriteSlot == -1; dx++) {
            s32 ncx = cx + dx;
            s32 ncz = cz + dz;
            s16 idx;
            if (ncx < 0 || ncx >= INK_GRID_DIM || ncz < 0 || ncz >= INK_GRID_DIM) {
                continue;
            }
            idx = sGridHeads[ncz * INK_GRID_DIM + ncx];
            while (idx != -1) {
                InkSplat *existing = &gInkSplats[idx];
                f32 vx = existing->pos[0] - pos[0];
                f32 vy = existing->pos[1] - pos[1];
                f32 vz = existing->pos[2] - pos[2];
                f32 distSq = vx * vx + vy * vy + vz * vz;
                f32 dotN = existing->normal[0] * n[0]
                         + existing->normal[1] * n[1]
                         + existing->normal[2] * n[2];
                if (existing->active && distSq < 46.0f * 46.0f && dotN > 0.85f) {
                    overwriteSlot = idx;
                    break;
                }
                idx = existing->nextInCell;
            }
        }
    }

    if (overwriteSlot != -1) {
        targetSlot = overwriteSlot;
        splat = &gInkSplats[targetSlot];
        if (radius < splat->radius && splat->teamId == teamId) {
            radius = splat->radius;
        }
    } else {
        targetSlot = sNextSplatSlot;
        sNextSplatSlot = (sNextSplatSlot + 1) % MAX_INK_SPLATS;
        splat = &gInkSplats[targetSlot];
        if (splat->active) {
            ink_grid_remove_splat(targetSlot);
        }
    }

    vec3f_copy(splat->pos, pos);
    vec3f_copy(splat->normal, n);
    splat->radius = radius;
    splat->active = TRUE;
    splat->teamId = teamId;
    splat->ownerId = ownerId;
    splat->surfaceKind = surfKind;
    splat->shapeSeed = (u8) (ink_rand() & 0xFF);
    splat->age = 0;

    if (overwriteSlot == -1) {
        splat->nextInCell = -1;
        splat->cellIndex = -1;
        ink_grid_insert_splat(targetSlot);
    }

    ink_conform_splat_vertices(splat);
}

void ink_system_reset(void) {
    s32 i;

    memset(gInkSplats, 0, sizeof(gInkSplats));
    memset(gInkProjectiles, 0, sizeof(gInkProjectiles));
    memset(gInkDroplets, 0, sizeof(gInkDroplets));
    memset(gInkPlayers, 0, sizeof(gInkPlayers));
    memset(sPrevLeftMouseDown, 0, sizeof(sPrevLeftMouseDown));

    for (i = 0; i < INK_GRID_CELLS; i++) {
        sGridHeads[i] = -1;
    }

    for (i = 0; i < MAX_INK_SPLATS; i++) {
        gInkSplats[i].nextInCell = -1;
        gInkSplats[i].cellIndex = -1;
    }

    for (i = 0; i < MAX_INK_PLAYERS; i++) {
        gInkPlayers[i].playerId = (u8) i;
        gInkPlayers[i].teamId = 0;
        gInkPlayers[i].weaponId = INK_WEAPON_BLASTER_MK1;
        gInkPlayers[i].inkTank = 100.0f;
        vec3f_set(gInkPlayers[i].wallNormal, 0.0f, 0.0f, 1.0f);
    }

    sNextSplatSlot = 0;
    sNextProjSlot = 0;
    sNextDropletSlot = 0;
}

s32 ink_query_floor(Vec3f pos, u8 teamId) {
    s32 cx = (s32) ((pos[0] + INK_WORLD_HALF) / INK_CELL_SIZE);
    s32 cz = (s32) ((pos[2] + INK_WORLD_HALF) / INK_CELL_SIZE);
    s32 dx, dz;

    for (dz = -1; dz <= 1; dz++) {
        for (dx = -1; dx <= 1; dx++) {
            s32 ncx = cx + dx;
            s32 ncz = cz + dz;
            s16 idx;
            if (ncx < 0 || ncx >= INK_GRID_DIM || ncz < 0 || ncz >= INK_GRID_DIM) {
                continue;
            }
            idx = sGridHeads[ncz * INK_GRID_DIM + ncx];
            while (idx != -1) {
                const InkSplat *s = &gInkSplats[idx];
                if (s->active && s->teamId == teamId && s->surfaceKind == INK_SURF_FLOOR) {
                    f32 vx = pos[0] - s->pos[0];
                    f32 vy = pos[1] - s->pos[1];
                    f32 vz = pos[2] - s->pos[2];
                    f32 horizSq = vx * vx + vz * vz;
                    f32 effectiveR = s->radius * 0.94f + 10.0f;
                    if (fabsf(vy) < 55.0f && horizSq <= effectiveR * effectiveR) {
                        return TRUE;
                    }
                }
                idx = s->nextInCell;
            }
        }
    }
    return FALSE;
}

s32 ink_query_wall(Vec3f pos, Vec3f wallNormal, u8 teamId) {
    s32 cx = (s32) ((pos[0] + INK_WORLD_HALF) / INK_CELL_SIZE);
    s32 cz = (s32) ((pos[2] + INK_WORLD_HALF) / INK_CELL_SIZE);
    s32 dx, dz;

    for (dz = -1; dz <= 1; dz++) {
        for (dx = -1; dx <= 1; dx++) {
            s32 ncx = cx + dx;
            s32 ncz = cz + dz;
            s16 idx;
            if (ncx < 0 || ncx >= INK_GRID_DIM || ncz < 0 || ncz >= INK_GRID_DIM) {
                continue;
            }
            idx = sGridHeads[ncz * INK_GRID_DIM + ncx];
            while (idx != -1) {
                const InkSplat *s = &gInkSplats[idx];
                if (s->active && s->teamId == teamId && s->surfaceKind == INK_SURF_WALL) {
                    f32 dotN = s->normal[0] * wallNormal[0]
                             + s->normal[1] * wallNormal[1]
                             + s->normal[2] * wallNormal[2];
                    if (dotN > 0.65f) {
                        f32 vx = pos[0] - s->pos[0];
                        f32 vy = pos[1] - s->pos[1];
                        f32 vz = pos[2] - s->pos[2];
                        f32 planeDist = fabsf(vx * s->normal[0] + vy * s->normal[1] + vz * s->normal[2]);
                        f32 distSq = vx * vx + vy * vy + vz * vz - planeDist * planeDist;
                        f32 effectiveR = s->radius * 0.96f + 16.0f;
                        if (planeDist < 60.0f && distSq <= effectiveR * effectiveR) {
                            return TRUE;
                        }
                    }
                }
                idx = s->nextInCell;
            }
        }
    }
    return FALSE;
}

static void ink_spawn_projectile(InkPlayerState *p, Vec3f origin, Vec3f dir) {
    const InkWeaponDef *weapon = &sInkWeapons[p->weaponId % INK_WEAPON_COUNT];
    InkProjectile *proj = &gInkProjectiles[sNextProjSlot];
    Vec3f aimDir, rightAxis, upAxis, refUp;
    f32 spreadU, spreadV;

    sNextProjSlot = (sNextProjSlot + 1) % MAX_INK_PROJECTILES;

    vec3f_copy(aimDir, dir);
    vec3f_normalize(aimDir);

    if (fabsf(aimDir[1]) < 0.92f) {
        vec3f_set(refUp, 0.0f, 1.0f, 0.0f);
    } else {
        vec3f_set(refUp, 0.0f, 0.0f, 1.0f);
    }
    vec3f_cross(rightAxis, aimDir, refUp);
    vec3f_normalize(rightAxis);
    vec3f_cross(upAxis, rightAxis, aimDir);
    vec3f_normalize(upAxis);

    spreadU = ink_rand_float(-weapon->spreadAngleRad, weapon->spreadAngleRad);
    spreadV = ink_rand_float(-weapon->spreadAngleRad * 0.6f, weapon->spreadAngleRad * 0.6f);

    aimDir[0] += rightAxis[0] * spreadU + upAxis[0] * spreadV;
    aimDir[1] += rightAxis[1] * spreadU + upAxis[1] * spreadV;
    aimDir[2] += rightAxis[2] * spreadU + upAxis[2] * spreadV;
    vec3f_normalize(aimDir);

    proj->active = TRUE;
    proj->teamId = p->teamId;
    proj->ownerId = p->playerId;
    proj->weaponId = p->weaponId;
    proj->age = 0;
    proj->maxLifetime = weapon->maxLifetimeFrames;
    proj->dripInterval = weapon->dripIntervalFrames;
    proj->radius = weapon->splatRadius;

    vec3f_copy(proj->pos, origin);
    proj->vel[0] = aimDir[0] * weapon->projectileSpeed;
    proj->vel[1] = aimDir[1] * weapon->projectileSpeed + 9.0f;
    proj->vel[2] = aimDir[2] * weapon->projectileSpeed;
}

static s32 ink_obj_is_hittable_enemy(struct Object *o) {
    const u32 hittableTypes = INTERACT_BOUNCE_TOP | INTERACT_BOUNCE_TOP2 | INTERACT_KOOPA
                            | INTERACT_HIT_FROM_BELOW | INTERACT_BULLY | INTERACT_BREAKABLE
                            | INTERACT_UNKNOWN_08;

    if (o == NULL || o == gMarioObject) {
        return FALSE;
    }
    if (!(o->activeFlags & ACTIVE_FLAG_ACTIVE) || o->oIntangibleTimer != 0) {
        return FALSE;
    }
    if (o->hitboxRadius <= 0.0f || o->hitboxHeight <= 0.0f) {
        return FALSE;
    }
    if (o->oInteractType & hittableTypes) {
        return TRUE;
    }
    if ((o->oInteractType & INTERACT_GRABBABLE) && (o->oInteractionSubtype & INT_SUBTYPE_KICKABLE)) {
        return TRUE;
    }
    return FALSE;
}

static s32 ink_projectile_check_enemy_hit(InkProjectile *proj, Vec3f startPos, Vec3f endPos) {
    static const s32 sEnemyLists[] = {
        OBJ_LIST_GENACTOR,
        OBJ_LIST_PUSHABLE,
        OBJ_LIST_DESTRUCTIVE,
        OBJ_LIST_LEVEL,
        OBJ_LIST_SURFACE,
    };
    Vec3f seg;
    f32 segLenSq;
    u32 listIdx;

    if (gObjectLists == NULL) {
        return FALSE;
    }

    vec3f_dif(seg, endPos, startPos);
    segLenSq = seg[0] * seg[0] + seg[1] * seg[1] + seg[2] * seg[2];
    if (segLenSq < 0.001f) {
        segLenSq = 0.001f;
    }

    for (listIdx = 0; listIdx < sizeof(sEnemyLists) / sizeof(sEnemyLists[0]); listIdx++) {
        struct ObjectNode *listHead = &gObjectLists[sEnemyLists[listIdx]];
        struct Object *obj = (struct Object *) listHead->next;

        while (obj != (struct Object *) listHead) {
            if (ink_obj_is_hittable_enemy(obj)) {
                f32 objMinY = obj->oPosY - obj->hitboxDownOffset - 18.0f;
                f32 objMaxY = obj->oPosY - obj->hitboxDownOffset + obj->hitboxHeight + 18.0f;
                f32 objMidY = 0.5f * (objMinY + objMaxY);
                f32 hitR = obj->hitboxRadius + 24.0f;
                f32 t = ((obj->oPosX - startPos[0]) * seg[0]
                       + (objMidY - startPos[1]) * seg[1]
                       + (obj->oPosZ - startPos[2]) * seg[2]) / segLenSq;
                f32 closestX, closestY, closestZ, dx, dz;

                if (t < 0.0f) t = 0.0f;
                if (t > 1.0f) t = 1.0f;

                closestX = startPos[0] + seg[0] * t;
                closestY = startPos[1] + seg[1] * t;
                closestZ = startPos[2] + seg[2] * t;

                dx = closestX - obj->oPosX;
                dz = closestZ - obj->oPosZ;

                if (closestY >= objMinY && closestY <= objMaxY && (dx * dx + dz * dz) <= hitR * hitR) {
                    Vec3f hitPos, splashNorm;
                    struct Surface *floorSurf = NULL;
                    f32 floorY;
                    s16 shotYaw = atan2s(proj->vel[2], proj->vel[0]);

                    vec3f_set(hitPos, closestX, closestY, closestZ);
                    vec3f_set(splashNorm, -proj->vel[0], 30.0f, -proj->vel[2]);
                    vec3f_normalize(splashNorm);

                    if ((obj->oInteractType & INTERACT_GRABBABLE)
                        && (obj->oInteractionSubtype & INT_SUBTYPE_KICKABLE)) {
                        // Launch Bob-ombs as if punched/kicked by Mario.
                        obj->oInteractStatus = INT_STATUS_INTERACTED | INT_STATUS_WAS_ATTACKED
                                             | INT_STATUS_MARIO_UNK1 | ATTACK_PUNCH;
                        obj->oMoveAngleYaw = shotYaw;
                    } else {
                        obj->oInteractStatus = INT_STATUS_INTERACTED | INT_STATUS_WAS_ATTACKED | ATTACK_PUNCH;
                        if (obj->oInteractType & INTERACT_BULLY) {
                            obj->oMoveAngleYaw = shotYaw;
                            obj->oForwardVel = 3392.0f / obj->hitboxRadius;
                        }
                    }

                    play_sound(SOUND_ACTION_HIT, obj->header.gfx.cameraToObject);
                    ink_spawn_droplets(hitPos, splashNorm, proj->teamId, 6, 18.0f);

                    floorY = find_floor(obj->oPosX, obj->oPosY + 40.0f, obj->oPosZ, &floorSurf);
                    if (floorSurf != NULL && floorY > -10000.0f && (obj->oPosY - floorY) < 400.0f) {
                        Vec3f floorPos, floorNorm;
                        vec3f_set(floorPos, obj->oPosX, floorY, obj->oPosZ);
                        vec3f_set(floorNorm, floorSurf->normal.x, floorSurf->normal.y, floorSurf->normal.z);
                        if (ink_surface_is_paintable(floorSurf, floorPos)) {
                            ink_stamp_splat(floorPos, floorNorm, proj->radius, proj->teamId, proj->ownerId);
                        }
                    }
                    return TRUE;
                }
            }
            obj = (struct Object *) obj->header.next;
        }
    }
    return FALSE;
}

void ink_system_update(void) {
    s32 i;

    for (i = 0; i < MAX_INK_SPLATS; i++) {
        if (gInkSplats[i].active && gInkSplats[i].age < 1000) {
            gInkSplats[i].age++;
        }
    }

    for (i = 0; i < MAX_INK_DROPLETS; i++) {
        InkDroplet *d = &gInkDroplets[i];
        if (!d->active) {
            continue;
        }
        d->vel[1] -= 2.0f;
        vec3f_add(d->pos, d->vel);
        d->age++;
        if (d->age >= d->maxAge) {
            d->active = FALSE;
        }
    }

    for (i = 0; i < MAX_INK_PROJECTILES; i++) {
        InkProjectile *proj = &gInkProjectiles[i];
        const InkWeaponDef *weapon;
        Vec3f nextPos, segDir, hitPos;
        struct Surface *hitSurf = NULL;
        f32 waterLevel;

        if (!proj->active) {
            continue;
        }

        weapon = &sInkWeapons[proj->weaponId % INK_WEAPON_COUNT];
        proj->age++;

        if (proj->age > proj->maxLifetime) {
            proj->active = FALSE;
            continue;
        }

        proj->vel[1] -= weapon->gravity;
        vec3f_sum(nextPos, proj->pos, proj->vel);
        vec3f_dif(segDir, nextPos, proj->pos);

        if (ink_projectile_check_enemy_hit(proj, proj->pos, nextPos)) {
            proj->active = FALSE;
            continue;
        }

        find_surface_on_ray(proj->pos, segDir, &hitSurf, hitPos);
        if (hitSurf != NULL) {
            Vec3f n;
            vec3f_set(n, hitSurf->normal.x, hitSurf->normal.y, hitSurf->normal.z);
            if (ink_surface_is_paintable(hitSurf, hitPos)) {
                ink_stamp_splat(hitPos, n, proj->radius, proj->teamId, proj->ownerId);
                ink_spawn_droplets(hitPos, n, proj->teamId, 4, 14.0f);
                play_sound(SOUND_GENERAL_QUIET_BUBBLE, gMarioState->marioObj->header.gfx.cameraToObject);
            }
            proj->active = FALSE;
            continue;
        }

        waterLevel = find_water_level(nextPos[0], nextPos[2]);
        if (waterLevel > -10000.0f && nextPos[1] <= waterLevel) {
            proj->active = FALSE;
            continue;
        }

        vec3f_copy(proj->pos, nextPos);

        // Paint a trail droplet directly onto the floor beneath the stream.
        if (proj->dripInterval > 0 && (proj->age % proj->dripInterval) == 0) {
            struct Surface *floorSurf = NULL;
            f32 floorY = find_floor(proj->pos[0], proj->pos[1], proj->pos[2], &floorSurf);
            if (floorSurf != NULL && floorY > -10000.0f && (proj->pos[1] - floorY) < 900.0f) {
                Vec3f dripPos, dripNorm;
                vec3f_set(dripPos, proj->pos[0], floorY, proj->pos[2]);
                vec3f_set(dripNorm, floorSurf->normal.x, floorSurf->normal.y, floorSurf->normal.z);
                if (ink_surface_is_paintable(floorSurf, dripPos)) {
                    ink_stamp_splat(dripPos, dripNorm, weapon->dripRadius, proj->teamId, proj->ownerId);
                }
            }
        }
    }
}

InkPlayerState *ink_get_player_state(struct MarioState *m) {
    u32 idx = 0;
    if (m != NULL && m->unk00 < MAX_INK_PLAYERS) {
        idx = m->unk00;
    }
    return &gInkPlayers[idx];
}

void ink_set_right_hand_world_pos(struct MarioState *m, Vec3f worldPos) {
    InkPlayerState *p = ink_get_player_state(m);
    vec3f_copy(p->rightHandPos, worldPos);
    p->hasRightHandPos = TRUE;
}

static s32 ink_can_aim_or_fire(struct MarioState *m) {
    u32 group = m->action & ACT_GROUP_MASK;

    if (m->squishTimer != 0 || m->heldObj != NULL) {
        return FALSE;
    }
    if (group == ACT_GROUP_CUTSCENE || group == ACT_GROUP_SUBMERGED || group == ACT_GROUP_AUTOMATIC) {
        return FALSE;
    }
    if (m->action == ACT_FIRST_PERSON || m->action == ACT_INK_SWIM_GROUND || m->action == ACT_INK_SWIM_WALL) {
        return FALSE;
    }
    if (m->action & (ACT_FLAG_INTANGIBLE | ACT_FLAG_ON_POLE | ACT_FLAG_HANGING)) {
        return FALSE;
    }
    return TRUE;
}

s32 ink_player_is_aiming(struct MarioState *m) {
    InkPlayerState *p = ink_get_player_state(m);
    return p->isAiming != 0;
}

f32 ink_player_get_aim_blend(struct MarioState *m) {
    InkPlayerState *p = ink_get_player_state(m);
    return p->aimBlend;
}

void ink_player_update_inputs(struct MarioState *m) {
    InkPlayerState *p = ink_get_player_state(m);
    u8 rmbDown = (gMouseButtons & MOUSE_BUTTON_RIGHT_MASK) != 0;
    u8 lmbDown = (gMouseButtons & MOUSE_BUTTON_LEFT_MASK) != 0;

    if (rmbDown && ink_can_aim_or_fire(m)) {
        p->isAiming = TRUE;
        p->isFiring = lmbDown;
        // Prevent left click from triggering punch/grab while aiming.
        m->input &= ~INPUT_B_PRESSED;
    } else {
        p->isAiming = FALSE;
        p->isFiring = FALSE;
    }
}

static void ink_compute_muzzle_pos(struct MarioState *m, s16 aimYaw, s16 aimPitch, Vec3f outMuzzle) {
    f32 sinY = sins(aimYaw);
    f32 cosY = coss(aimYaw);
    f32 cosP = coss(aimPitch);
    f32 sinP = sins(aimPitch);

    // Right-hand side offset relative to aim direction (in SM64, +X is right when facing +Z? Let's use cross(up, fwd)).
    // Forward = (sinY * cosP, -sinP, cosY * cosP); Right = (-cosY, 0, sinY)
    f32 fwdX = sinY * cosP;
    f32 fwdY = -sinP;
    f32 fwdZ = cosY * cosP;
    f32 rightX = -cosY;
    f32 rightZ = sinY;

    outMuzzle[0] = m->pos[0] + rightX * 26.0f + fwdX * 42.0f;
    outMuzzle[1] = m->pos[1] + 88.0f + fwdY * 42.0f;
    outMuzzle[2] = m->pos[2] + rightZ * 26.0f + fwdZ * 42.0f;
}

void ink_player_update(struct MarioState *m) {
    InkPlayerState *p = ink_get_player_state(m);
    u8 lmbDown = (gMouseButtons & MOUSE_BUTTON_LEFT_MASK) != 0;
    u8 lmbJustPressed = lmbDown && !sPrevLeftMouseDown[p->playerId];
    sPrevLeftMouseDown[p->playerId] = lmbDown;

    p->onInkFloor = (m->floor != NULL) ? (u8) ink_query_floor(m->pos, p->teamId) : FALSE;
    p->isSubmerged = (m->action == ACT_INK_SWIM_GROUND || m->action == ACT_INK_SWIM_WALL);

    if (p->fireCooldown > 0) {
        p->fireCooldown--;
    }
    if (p->recoilTimer > 0) {
        p->recoilTimer--;
    }

    if (p->isAiming) {
        Vec3f rayOrig, rayDir, raySpan, hitPos, shotDir;
        struct Surface *hitSurf = NULL;
        const InkWeaponDef *weapon = &sInkWeapons[p->weaponId % INK_WEAPON_COUNT];

        p->aimBlend = approach_f32(p->aimBlend, 1.0f, 0.22f, 0.22f);

        camera_get_aim_ray(rayOrig, rayDir, &p->aimYaw, &p->aimPitch);

        raySpan[0] = rayDir[0] * 6000.0f;
        raySpan[1] = rayDir[1] * 6000.0f;
        raySpan[2] = rayDir[2] * 6000.0f;
        find_surface_on_ray(rayOrig, raySpan, &hitSurf, hitPos);

        if (hitSurf != NULL) {
            vec3f_copy(p->aimTarget, hitPos);
        } else {
            vec3f_sum(p->aimTarget, rayOrig, raySpan);
        }

        // Face the aim direction smoothly while grounded or airborne aiming.
        if (m->action == ACT_IDLE || m->action == ACT_WALKING || m->action == ACT_BRAKING
            || m->action == ACT_DECELERATING || (m->action & ACT_FLAG_AIR)) {
            s16 diff = p->aimYaw - m->faceAngle[1];
            m->faceAngle[1] += (s16) (diff * 0.45f);
        }

        {
            Vec3f handOrigin;
            f32 distToTarget, horiz;

            if (p->hasRightHandPos) {
                vec3f_copy(handOrigin, p->rightHandPos);
            } else {
                ink_compute_muzzle_pos(m, p->aimYaw, p->aimPitch, handOrigin);
            }

            vec3f_dif(shotDir, p->aimTarget, handOrigin);
            distToTarget = vec3f_length(shotDir);
            if (distToTarget < 110.0f) {
                vec3f_copy(shotDir, rayDir);
            } else {
                vec3f_normalize(shotDir);
            }

            horiz = sqrtf(shotDir[0] * shotDir[0] + shotDir[2] * shotDir[2]);
            p->gunYaw = atan2s(shotDir[2], shotDir[0]);
            p->gunPitch = atan2s(horiz, -shotDir[1]);

            {
                // Barrel nozzle sits at local (0, +14, +36) relative to the right-hand grip.
                f32 upX = sins(p->gunYaw) * sins(p->gunPitch);
                f32 upY = coss(p->gunPitch);
                f32 upZ = coss(p->gunYaw) * sins(p->gunPitch);
                p->muzzlePos[0] = handOrigin[0] + shotDir[0] * 36.0f + upX * 14.0f;
                p->muzzlePos[1] = handOrigin[1] + shotDir[1] * 36.0f + upY * 14.0f;
                p->muzzlePos[2] = handOrigin[2] + shotDir[2] * 36.0f + upZ * 14.0f;
            }

            if (p->isFiring && (lmbJustPressed || p->fireCooldown == 0)) {
                ink_spawn_projectile(p, p->muzzlePos, shotDir);
                p->fireCooldown = weapon->fireCooldownFrames;
                p->recoilTimer = 3;
                play_sound(SOUND_ACTION_THROW, m->marioObj->header.gfx.cameraToObject);
            }
        }
    } else {
        p->aimBlend = approach_f32(p->aimBlend, 0.0f, 0.18f, 0.18f);
        p->aimYaw = m->faceAngle[1];
        p->aimPitch = 0;
        p->gunYaw = m->faceAngle[1];
        p->gunPitch = 0;
        ink_compute_muzzle_pos(m, m->faceAngle[1], 0, p->muzzlePos);
    }

    // Attempt entering ink swim if Shift (Z_TRIG) is held and Mario is on painted ground or pushing a painted wall.
    if (m->action != ACT_INK_SWIM_GROUND && m->action != ACT_INK_SWIM_WALL
        && (m->controller->buttonDown & Z_TRIG) && m->heldObj == NULL && m->squishTimer == 0) {
        if (m->wall != NULL && (m->action & (ACT_FLAG_AIR | ACT_FLAG_MOVING | ACT_FLAG_STATIONARY))) {
            ink_player_try_enter_wall_swim(m, m->wall);
        }
        if (m->action != ACT_INK_SWIM_WALL) {
            ink_player_try_enter_swim(m);
        }
    }
}

s32 ink_player_try_enter_swim(struct MarioState *m) {
    InkPlayerState *p = ink_get_player_state(m);
    u32 group = m->action & ACT_GROUP_MASK;

    if (m->heldObj != NULL || m->squishTimer != 0) {
        return FALSE;
    }
    if (!(m->controller->buttonDown & Z_TRIG)) {
        return FALSE;
    }
    if (group != ACT_GROUP_STATIONARY && group != ACT_GROUP_MOVING) {
        return FALSE;
    }
    if (m->action == ACT_INK_SWIM_GROUND || m->action == ACT_INK_SWIM_WALL
        || m->action == ACT_FIRST_PERSON || (m->action & ACT_FLAG_INTANGIBLE)) {
        return FALSE;
    }
    if (m->floor == NULL || m->pos[1] > m->floorHeight + 25.0f) {
        return FALSE;
    }
    if (!ink_query_floor(m->pos, p->teamId)) {
        return FALSE;
    }

    play_sound(SOUND_ACTION_SWIM, m->marioObj->header.gfx.cameraToObject);
    return set_mario_action(m, ACT_INK_SWIM_GROUND, 0);
}

s32 ink_player_try_enter_wall_swim(struct MarioState *m, struct Surface *wall) {
    InkPlayerState *p = ink_get_player_state(m);
    Vec3f wallN, probePos;
    f32 hLen;

    if (wall == NULL || m->heldObj != NULL || m->squishTimer != 0) {
        return FALSE;
    }
    if (!(m->controller->buttonDown & Z_TRIG)) {
        return FALSE;
    }
    if (m->action & (ACT_FLAG_INTANGIBLE | ACT_FLAG_ON_POLE | ACT_FLAG_HANGING)) {
        return FALSE;
    }
    if (wall->type == SURFACE_BURNING || fabsf(wall->normal.y) > 0.65f) {
        return FALSE;
    }

    vec3f_set(wallN, wall->normal.x, wall->normal.y, wall->normal.z);
    hLen = sqrtf(wallN[0] * wallN[0] + wallN[2] * wallN[2]);
    if (hLen < 0.01f) {
        return FALSE;
    }
    vec3f_normalize(wallN);

    vec3f_set(probePos, m->pos[0], m->pos[1] + 45.0f, m->pos[2]);
    if (!ink_query_wall(probePos, wallN, p->teamId)) {
        // Also sample slightly lower in case Mario is near the bottom of a painted wall.
        probePos[1] = m->pos[1] + 20.0f;
        if (!ink_query_wall(probePos, wallN, p->teamId)) {
            return FALSE;
        }
    }

    vec3f_copy(p->wallNormal, wallN);
    p->wallSwimSpeed = 0.0f;
    m->vel[0] = 0.0f;
    m->vel[1] = 0.0f;
    m->vel[2] = 0.0f;
    m->forwardVel = 0.0f;
    m->faceAngle[1] = atan2s(wallN[2], wallN[0]) + 0x8000;
    play_sound(SOUND_ACTION_SWIM, m->marioObj->header.gfx.cameraToObject);
    return set_mario_action(m, ACT_INK_SWIM_WALL, 0);
}

static struct Surface *ink_probe_wall_ahead(struct MarioState *m, Vec3f outHitPos) {
    Vec3f orig, dir;
    struct Surface *hitSurf = NULL;
    s16 yaw = (m->input & INPUT_NONZERO_ANALOG) ? m->intendedYaw : m->faceAngle[1];

    vec3f_set(orig, m->pos[0], m->pos[1] + 45.0f, m->pos[2]);
    vec3f_set(dir, sins(yaw) * 60.0f, 0.0f, coss(yaw) * 60.0f);
    find_surface_on_ray(orig, dir, &hitSurf, outHitPos);
    if (hitSurf != NULL && fabsf(hitSurf->normal.y) <= 0.65f) {
        return hitSurf;
    }
    return NULL;
}

s32 act_ink_swim_ground(struct MarioState *m) {
    InkPlayerState *p = ink_get_player_state(m);
    f32 targetSpeed;
    s16 targetYaw;
    Vec3f wallHit;
    struct Surface *aheadWall;
    s32 stepResult;

    if (m->pos[1] < m->waterLevel - 100) {
        return set_water_plunge_action(m);
    }

    if (m->input & INPUT_A_PRESSED) {
        m->vel[1] = 44.0f;
        m->forwardVel *= 0.9f;
        return set_mario_action(m, ACT_JUMP, 0);
    }

    if (!(m->controller->buttonDown & Z_TRIG)) {
        if (m->forwardVel > 10.0f) {
            return set_mario_action(m, ACT_WALKING, 0);
        }
        return set_mario_action(m, ACT_IDLE, 0);
    }

    if (!ink_query_floor(m->pos, p->teamId)) {
        if (m->forwardVel > 14.0f) {
            return set_mario_action(m, ACT_CROUCH_SLIDE, 0);
        }
        return set_mario_action(m, ACT_CROUCHING, 0);
    }

    if (m->input & INPUT_NONZERO_ANALOG) {
        targetSpeed = (m->intendedMag / 32.0f) * INK_SWIM_MAX_SPEED;
        targetYaw = m->intendedYaw;
        m->faceAngle[1] = targetYaw - approach_s32((s16)(targetYaw - m->faceAngle[1]), 0, 0x1000, 0x1000);
        m->forwardVel = approach_f32(m->forwardVel, targetSpeed, INK_SWIM_ACCEL, 3.0f);
    } else {
        m->forwardVel = approach_f32(m->forwardVel, 0.0f, 3.5f, 3.5f);
    }

    m->vel[0] = m->forwardVel * sins(m->faceAngle[1]);
    m->vel[2] = m->forwardVel * coss(m->faceAngle[1]);

    stepResult = perform_ground_step(m);

    // Check wall climbing entry if pushing into a painted wall.
    if ((m->input & INPUT_NONZERO_ANALOG)
        && (stepResult == GROUND_STEP_HIT_WALL || m->wall != NULL)) {
        if (ink_player_try_enter_wall_swim(m, m->wall)) {
            return TRUE;
        }
    }
    if ((m->input & INPUT_NONZERO_ANALOG) && (aheadWall = ink_probe_wall_ahead(m, wallHit)) != NULL) {
        if (ink_player_try_enter_wall_swim(m, aheadWall)) {
            return TRUE;
        }
    }

    if (stepResult == GROUND_STEP_LEFT_GROUND) {
        return set_mario_action(m, ACT_FREEFALL, 0);
    }

    if (m->forwardVel > 14.0f && (gGlobalTimer % 5) == 0) {
        Vec3f n;
        vec3f_set(n, m->floor->normal.x, m->floor->normal.y, m->floor->normal.z);
        ink_spawn_droplets(m->pos, n, p->teamId, 2, 10.0f);
        if ((gGlobalTimer % 10) == 0) {
            play_sound(SOUND_ACTION_SWIM_FAST, m->marioObj->header.gfx.cameraToObject);
        }
    }

    m->peakHeight = m->pos[1];
    vec3f_copy(m->marioObj->header.gfx.pos, m->pos);
    vec3s_set(m->marioObj->header.gfx.angle, 0, m->faceAngle[1], 0);
    return FALSE;
}

s32 act_ink_swim_wall(struct MarioState *m) {
    InkPlayerState *p = ink_get_player_state(m);
    Vec3f wallN, worldUp, wallRight, wallUp;
    Vec3f stickDir, probeOrig, probeDir, hitPos, nextPos, probeInk;
    struct Surface *hitSurf = NULL;
    struct Surface *floorSurf = NULL;
    f32 climbSpeed = -INK_WALL_SLIDE_DOWN_SPEED;
    f32 strafeSpeed = 0.0f;
    f32 floorY;

    if (m->pos[1] < m->waterLevel - 100) {
        return set_water_plunge_action(m);
    }

    if (!(m->controller->buttonDown & Z_TRIG)) {
        m->vel[0] = p->wallNormal[0] * 8.0f;
        m->vel[2] = p->wallNormal[2] * 8.0f;
        m->forwardVel = 8.0f;
        return set_mario_action(m, ACT_FREEFALL, 0);
    }

    if (m->input & INPUT_A_PRESSED) {
        m->faceAngle[1] = atan2s(p->wallNormal[2], p->wallNormal[0]);
        m->vel[1] = 42.0f;
        m->forwardVel = 24.0f;
        m->vel[0] = p->wallNormal[0] * 24.0f;
        m->vel[2] = p->wallNormal[2] * 24.0f;
        return set_mario_action(m, ACT_JUMP, 0);
    }

    vec3f_copy(wallN, p->wallNormal);
    vec3f_normalize(wallN);
    vec3f_set(worldUp, 0.0f, 1.0f, 0.0f);
    vec3f_cross(wallRight, worldUp, wallN);
    vec3f_normalize(wallRight);
    vec3f_cross(wallUp, wallN, wallRight);
    vec3f_normalize(wallUp);

    if (m->input & INPUT_NONZERO_ANALOG) {
        f32 mag = m->intendedMag / 32.0f;
        f32 pushIntoWall;
        f32 side;

        vec3f_set(stickDir, sins(m->intendedYaw), 0.0f, coss(m->intendedYaw));
        pushIntoWall = -(stickDir[0] * wallN[0] + stickDir[2] * wallN[2]);
        side = stickDir[0] * wallRight[0] + stickDir[2] * wallRight[2];

        climbSpeed = pushIntoWall * INK_WALL_CLIMB_SPEED * mag;
        strafeSpeed = side * INK_WALL_STRAFE_SPEED * mag;
    }

    p->wallSwimSpeed = sqrtf(climbSpeed * climbSpeed + strafeSpeed * strafeSpeed);

    nextPos[0] = m->pos[0] + wallUp[0] * climbSpeed + wallRight[0] * strafeSpeed;
    nextPos[1] = m->pos[1] + wallUp[1] * climbSpeed + wallRight[1] * strafeSpeed;
    nextPos[2] = m->pos[2] + wallUp[2] * climbSpeed + wallRight[2] * strafeSpeed;

    // Keep Mario snapped to the wall surface along -wallN.
    probeOrig[0] = nextPos[0] + wallN[0] * 40.0f;
    probeOrig[1] = nextPos[1] + 40.0f;
    probeOrig[2] = nextPos[2] + wallN[2] * 40.0f;
    vec3f_set(probeDir, -wallN[0] * 95.0f, 0.0f, -wallN[2] * 95.0f);
    find_surface_on_ray(probeOrig, probeDir, &hitSurf, hitPos);

    if (hitSurf == NULL || fabsf(hitSurf->normal.y) > 0.65f) {
        // Check if Mario climbed past the top lip of a wall onto a ledge floor.
        if (climbSpeed > 2.0f) {
            Vec3f topCheck;
            struct Surface *topFloor = NULL;
            f32 topFloorY;

            topCheck[0] = nextPos[0] - wallN[0] * 42.0f;
            topCheck[1] = nextPos[1] + 80.0f;
            topCheck[2] = nextPos[2] - wallN[2] * 42.0f;
            topFloorY = find_floor(topCheck[0], topCheck[1], topCheck[2], &topFloor);

            if (topFloor != NULL && topFloorY > m->pos[1] - 20.0f && topFloorY <= nextPos[1] + 85.0f) {
                m->pos[0] = topCheck[0];
                m->pos[1] = topFloorY + 6.0f;
                m->pos[2] = topCheck[2];
                m->floor = topFloor;
                m->floorHeight = topFloorY;
                m->faceAngle[1] = atan2s(-wallN[2], -wallN[0]);
                m->forwardVel = 24.0f;
                m->vel[1] = 24.0f;
                m->peakHeight = m->pos[1];
                return set_mario_action(m, ACT_JUMP, 0);
            }
        }

        // Detached from wall edge laterally or downward.
        m->vel[0] = wallN[0] * 10.0f;
        m->vel[2] = wallN[2] * 10.0f;
        m->forwardVel = 10.0f;
        return set_mario_action(m, ACT_FREEFALL, 0);
    }

    vec3f_set(wallN, hitSurf->normal.x, hitSurf->normal.y, hitSurf->normal.z);
    vec3f_normalize(wallN);
    vec3f_copy(p->wallNormal, wallN);

    nextPos[0] = hitPos[0] + wallN[0] * INK_WALL_STANDOFF;
    nextPos[1] = hitPos[1] - 40.0f;
    nextPos[2] = hitPos[2] + wallN[2] * INK_WALL_STANDOFF;

    // Check if the destination on the wall still has painted ink.
    vec3f_set(probeInk, nextPos[0], nextPos[1] + 40.0f, nextPos[2]);
    if (!ink_query_wall(probeInk, wallN, p->teamId)) {
        // Allow cresting onto a dry top edge if climbing near the very top of the wall.
        if (climbSpeed > 2.0f) {
            Vec3f topProbeOrig, topProbeHit;
            struct Surface *topWallSurf = NULL;
            topProbeOrig[0] = nextPos[0] + wallN[0] * 40.0f;
            topProbeOrig[1] = nextPos[1] + 95.0f;
            topProbeOrig[2] = nextPos[2] + wallN[2] * 40.0f;
            find_surface_on_ray(topProbeOrig, probeDir, &topWallSurf, topProbeHit);
            if (topWallSurf == NULL) {
                Vec3f topCheck;
                struct Surface *topFloor = NULL;
                f32 topFloorY;
                topCheck[0] = nextPos[0] - wallN[0] * 42.0f;
                topCheck[1] = nextPos[1] + 100.0f;
                topCheck[2] = nextPos[2] - wallN[2] * 42.0f;
                topFloorY = find_floor(topCheck[0], topCheck[1], topCheck[2], &topFloor);
                if (topFloor != NULL && topFloorY > m->pos[1] && topFloorY <= nextPos[1] + 100.0f) {
                    m->pos[0] = topCheck[0];
                    m->pos[1] = topFloorY + 6.0f;
                    m->pos[2] = topCheck[2];
                    m->floor = topFloor;
                    m->floorHeight = topFloorY;
                    m->faceAngle[1] = atan2s(-wallN[2], -wallN[0]);
                    m->forwardVel = 24.0f;
                    m->vel[1] = 24.0f;
                    m->peakHeight = m->pos[1];
                    return set_mario_action(m, ACT_JUMP, 0);
                }
            }
        }

        // Check if we slid down to the floor while losing wall ink.
        floorY = find_floor(nextPos[0], nextPos[1] + 20.0f, nextPos[2], &floorSurf);
        if (floorSurf != NULL && nextPos[1] <= floorY + 12.0f) {
            m->pos[0] = nextPos[0];
            m->pos[1] = floorY;
            m->pos[2] = nextPos[2];
            m->floor = floorSurf;
            m->floorHeight = floorY;
            if (ink_query_floor(m->pos, p->teamId)) {
                return set_mario_action(m, ACT_INK_SWIM_GROUND, 0);
            }
            return set_mario_action(m, ACT_CROUCHING, 0);
        }

        // Ran out of ink on the wall mid-air: pop off cleanly.
        m->vel[0] = wallN[0] * 12.0f;
        m->vel[2] = wallN[2] * 12.0f;
        m->forwardVel = 12.0f;
        return set_mario_action(m, ACT_FREEFALL, 0);
    }

    // Clamp against floor when sliding downward.
    floorY = find_floor(nextPos[0], nextPos[1] + 20.0f, nextPos[2], &floorSurf);
    if (floorSurf != NULL && nextPos[1] <= floorY + 2.0f && climbSpeed < 0.0f) {
        m->pos[0] = nextPos[0];
        m->pos[1] = floorY;
        m->pos[2] = nextPos[2];
        m->floor = floorSurf;
        m->floorHeight = floorY;
        if (ink_query_floor(m->pos, p->teamId)) {
            return set_mario_action(m, ACT_INK_SWIM_GROUND, 0);
        }
        return set_mario_action(m, ACT_CROUCHING, 0);
    }

    // Clamp against ceiling when climbing upward.
    m->ceilHeight = vec3f_find_ceil(nextPos, nextPos[1], &m->ceil);
    if (nextPos[1] + 90.0f > m->ceilHeight) {
        nextPos[1] = m->ceilHeight - 90.0f;
    }

    vec3f_copy(m->pos, nextPos);
    if (floorSurf != NULL) {
        m->floor = floorSurf;
        m->floorHeight = floorY;
    }

    m->faceAngle[1] = atan2s(wallN[2], wallN[0]) + 0x8000;
    m->peakHeight = m->pos[1];

    if (p->wallSwimSpeed > 8.0f && (gGlobalTimer % 5) == 0) {
        ink_spawn_droplets(hitPos, wallN, p->teamId, 2, 10.0f);
        if ((gGlobalTimer % 10) == 0) {
            play_sound(SOUND_ACTION_SWIM_FAST, m->marioObj->header.gfx.cameraToObject);
        }
    }

    vec3f_copy(m->marioObj->header.gfx.pos, m->pos);
    vec3s_set(m->marioObj->header.gfx.angle, 0, m->faceAngle[1], 0);
    return FALSE;
}
