#include <math.h>
#include <PR/ultratypes.h>
#include <PR/gbi.h>

#include "sm64.h"
#include "area.h"
#include "camera.h"
#include "config.h"
#include "engine/math_util.h"
#include "game_init.h"
#include "ink_system.h"
#include "level_update.h"
#include "mario.h"
#include "memory.h"
#include "rendering_graph_node.h"

// Implemented in rendering_graph_node.c
void geo_append_world_display_list(void *displayList, s16 layer, Mat4 *modelMtx);

static Gfx sInkDecalBeginDL[] = {
    gsDPPipeSync(),
    gsSPClearGeometryMode(G_LIGHTING | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR),
    gsSPSetGeometryMode(G_SHADE | G_SHADING_SMOOTH | G_CULL_BACK),
    gsSPTexture(0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF),
    gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE),
    gsSPEndDisplayList(),
};

static Gfx sInkSolidEndDL[] = {
    gsDPPipeSync(),
    gsSPSetGeometryMode(G_LIGHTING | G_CULL_BACK),
    gsSPEndDisplayList(),
};

static void ink_fill_vtx(Vtx *v, f32 x, f32 y, f32 z, u8 r, u8 g, u8 b) {
    v->v.ob[0] = (s16) x;
    v->v.ob[1] = (s16) y;
    v->v.ob[2] = (s16) z;
    v->v.flag = 0;
    v->v.tc[0] = 0;
    v->v.tc[1] = 0;
    v->v.cn[0] = r;
    v->v.cn[1] = g;
    v->v.cn[2] = b;
    v->v.cn[3] = 255;
}

static void ink_append_box_verts(Vtx *verts, s32 baseVtx, Gfx **dlPtr,
                                 f32 x0, f32 y0, f32 z0,
                                 f32 x1, f32 y1, f32 z1,
                                 u8 r, u8 g, u8 b) {
    Gfx *dl = *dlPtr;
    u8 rSide = (u8) (r * 0.85f);
    u8 gSide = (u8) (g * 0.85f);
    u8 bSide = (u8) (b * 0.85f);
    u8 rBot  = (u8) (r * 0.68f);
    u8 gBot  = (u8) (g * 0.68f);
    u8 bBot  = (u8) (b * 0.68f);

    ink_fill_vtx(&verts[baseVtx + 0], x0, y0, z1, rSide, gSide, bSide);
    ink_fill_vtx(&verts[baseVtx + 1], x1, y0, z1, rSide, gSide, bSide);
    ink_fill_vtx(&verts[baseVtx + 2], x1, y1, z1, r, g, b);
    ink_fill_vtx(&verts[baseVtx + 3], x0, y1, z1, r, g, b);
    ink_fill_vtx(&verts[baseVtx + 4], x0, y0, z0, rBot, gBot, bBot);
    ink_fill_vtx(&verts[baseVtx + 5], x1, y0, z0, rBot, gBot, bBot);
    ink_fill_vtx(&verts[baseVtx + 6], x1, y1, z0, rSide, gSide, bSide);
    ink_fill_vtx(&verts[baseVtx + 7], x0, y1, z0, rSide, gSide, bSide);

    gSPVertex(dl++, VIRTUAL_TO_PHYSICAL(&verts[baseVtx]), 8, 0);
    // Front (+Z) & Back (-Z)
    gSP2Triangles(dl++, 0, 1, 2, 0, 0, 2, 3, 0);
    gSP2Triangles(dl++, 5, 4, 7, 0, 5, 7, 6, 0);
    // Top (+Y) & Bottom (-Y)
    gSP2Triangles(dl++, 3, 2, 6, 0, 3, 6, 7, 0);
    gSP2Triangles(dl++, 4, 5, 1, 0, 4, 1, 0, 0);
    // Right (+X) & Left (-X)
    gSP2Triangles(dl++, 1, 5, 6, 0, 1, 6, 2, 0);
    gSP2Triangles(dl++, 4, 0, 3, 0, 4, 3, 7, 0);

    *dlPtr = dl;
}

static void ink_render_splats(Vec3f camPos) {
    s32 i, j;
    s32 visibleCount = 0;
    Gfx *dlHead;
    Gfx *dl;
    const f32 maxDistSq = 6500.0f * 6500.0f;

    for (i = 0; i < MAX_INK_SPLATS; i++) {
        if (gInkSplats[i].active) {
            f32 dx = gInkSplats[i].pos[0] - camPos[0];
            f32 dy = gInkSplats[i].pos[1] - camPos[1];
            f32 dz = gInkSplats[i].pos[2] - camPos[2];
            if (dx * dx + dy * dy + dz * dz <= maxDistSq) {
                visibleCount++;
            }
        }
    }

    if (visibleCount == 0) {
        return;
    }

    // 2 setup/teardown cmds + up to 6 cmds per splat (1 gSPVertex + 5 gSP2Triangles) + 1 end
    dlHead = alloc_display_list((3 + visibleCount * 6) * sizeof(Gfx));
    if (dlHead == NULL) {
        return;
    }
    dl = dlHead;
    gSPDisplayList(dl++, VIRTUAL_TO_PHYSICAL(sInkDecalBeginDL));

    for (i = 0; i < MAX_INK_SPLATS; i++) {
        InkSplat *s = &gInkSplats[i];
        f32 dx, dy, dz;
        Vtx *vtxBuf;

        if (!s->active) {
            continue;
        }
        dx = s->pos[0] - camPos[0];
        dy = s->pos[1] - camPos[1];
        dz = s->pos[2] - camPos[2];
        if (dx * dx + dy * dy + dz * dz > maxDistSq) {
            continue;
        }

        if (s->age < 4) {
            f32 scale = 0.40f + 0.15f * (f32) s->age;
            vtxBuf = alloc_display_list((INK_SPLAT_SEGMENTS + 1) * sizeof(Vtx));
            if (vtxBuf == NULL) {
                break;
            }
            vtxBuf[0] = s->verts[0];
            for (j = 1; j <= INK_SPLAT_SEGMENTS; j++) {
                vtxBuf[j] = s->verts[j];
                vtxBuf[j].v.ob[0] = (s16) (s->pos[0] + ((f32) s->verts[j].v.ob[0] - s->pos[0]) * scale);
                vtxBuf[j].v.ob[1] = (s16) (s->pos[1] + ((f32) s->verts[j].v.ob[1] - s->pos[1]) * scale);
                vtxBuf[j].v.ob[2] = (s16) (s->pos[2] + ((f32) s->verts[j].v.ob[2] - s->pos[2]) * scale);
            }
        } else {
            vtxBuf = s->verts;
        }

        gSPVertex(dl++, VIRTUAL_TO_PHYSICAL(vtxBuf), INK_SPLAT_SEGMENTS + 1, 0);
        for (j = 0; j < INK_SPLAT_SEGMENTS; j += 2) {
            s32 v1 = j + 1;
            s32 v2 = j + 2;
            s32 v3 = (j + 2 >= INK_SPLAT_SEGMENTS) ? 1 : (j + 3);
            gSP2Triangles(dl++, 0, v1, v2, 0, 0, v2, v3, 0);
        }
    }

    gSPDisplayList(dl++, VIRTUAL_TO_PHYSICAL(sInkSolidEndDL));
    gSPEndDisplayList(dl);

    geo_append_world_display_list((void *) VIRTUAL_TO_PHYSICAL(dlHead), LAYER_OPAQUE_DECAL, NULL);
}

static void ink_render_projectiles_and_droplets(void) {
    s32 i;
    s32 projCount = 0;
    s32 dropCount = 0;
    Gfx *dlHead;
    Gfx *dl;
    Vtx *vtxPool;
    s32 vtxOffset = 0;

    for (i = 0; i < MAX_INK_PROJECTILES; i++) {
        if (gInkProjectiles[i].active) projCount++;
    }
    for (i = 0; i < MAX_INK_DROPLETS; i++) {
        if (gInkDroplets[i].active) dropCount++;
    }
    if (projCount == 0 && dropCount == 0) {
        return;
    }

    vtxPool = alloc_display_list((projCount * 6 + dropCount * 4) * sizeof(Vtx));
    dlHead = alloc_display_list((3 + projCount * 5 + dropCount * 3) * sizeof(Gfx));
    if (vtxPool == NULL || dlHead == NULL) {
        return;
    }

    dl = dlHead;
    gSPDisplayList(dl++, VIRTUAL_TO_PHYSICAL(sInkDecalBeginDL));

    // Render flying ink blobs as elongated octahedra aligned to velocity.
    for (i = 0; i < MAX_INK_PROJECTILES; i++) {
        InkProjectile *p = &gInkProjectiles[i];
        const InkTeamPalette *pal;
        Vec3f fwd, right, up, refUp;
        Vtx *v;
        f32 len = 26.0f;
        f32 wid = 13.0f;

        if (!p->active) {
            continue;
        }
        pal = &gInkTeamPalettes[p->teamId % MAX_INK_TEAMS];
        vec3f_copy(fwd, p->vel);
        if (vec3f_length(fwd) < 0.01f) {
            vec3f_set(fwd, 0.0f, 0.0f, 1.0f);
        } else {
            vec3f_normalize(fwd);
        }
        if (fabsf(fwd[1]) < 0.92f) {
            vec3f_set(refUp, 0.0f, 1.0f, 0.0f);
        } else {
            vec3f_set(refUp, 0.0f, 0.0f, 1.0f);
        }
        vec3f_cross(right, fwd, refUp);
        vec3f_normalize(right);
        vec3f_cross(up, right, fwd);
        vec3f_normalize(up);

        v = &vtxPool[vtxOffset];
        vtxOffset += 6;

        // 0: nose, 1: tail, 2: +right, 3: +up, 4: -right, 5: -up
        ink_fill_vtx(&v[0], p->pos[0] + fwd[0] * len, p->pos[1] + fwd[1] * len, p->pos[2] + fwd[2] * len,
                     pal->highlight.r, pal->highlight.g, pal->highlight.b);
        ink_fill_vtx(&v[1], p->pos[0] - fwd[0] * (len * 1.4f), p->pos[1] - fwd[1] * (len * 1.4f), p->pos[2] - fwd[2] * (len * 1.4f),
                     pal->dark.r, pal->dark.g, pal->dark.b);
        ink_fill_vtx(&v[2], p->pos[0] + right[0] * wid, p->pos[1] + right[1] * wid, p->pos[2] + right[2] * wid,
                     pal->main.r, pal->main.g, pal->main.b);
        ink_fill_vtx(&v[3], p->pos[0] + up[0] * wid, p->pos[1] + up[1] * wid, p->pos[2] + up[2] * wid,
                     pal->highlight.r, pal->highlight.g, pal->highlight.b);
        ink_fill_vtx(&v[4], p->pos[0] - right[0] * wid, p->pos[1] - right[1] * wid, p->pos[2] - right[2] * wid,
                     pal->dark.r, pal->dark.g, pal->dark.b);
        ink_fill_vtx(&v[5], p->pos[0] - up[0] * wid, p->pos[1] - up[1] * wid, p->pos[2] - up[2] * wid,
                     pal->dark.r, pal->dark.g, pal->dark.b);

        gSPVertex(dl++, VIRTUAL_TO_PHYSICAL(v), 6, 0);
        gSP2Triangles(dl++, 0, 2, 3, 0, 0, 3, 4, 0);
        gSP2Triangles(dl++, 0, 4, 5, 0, 0, 5, 2, 0);
        gSP2Triangles(dl++, 1, 3, 2, 0, 1, 4, 3, 0);
        gSP2Triangles(dl++, 1, 5, 4, 0, 1, 2, 5, 0);
    }

    // Render splash droplets as compact tetrahedra.
    for (i = 0; i < MAX_INK_DROPLETS; i++) {
        InkDroplet *d = &gInkDroplets[i];
        const InkTeamPalette *pal;
        Vtx *v;
        f32 r = 9.0f * d->scale * (1.0f - 0.5f * ((f32) d->age / (f32) d->maxAge));

        if (!d->active) {
            continue;
        }
        pal = &gInkTeamPalettes[d->teamId % MAX_INK_TEAMS];
        v = &vtxPool[vtxOffset];
        vtxOffset += 4;

        ink_fill_vtx(&v[0], d->pos[0], d->pos[1] + r, d->pos[2], pal->highlight.r, pal->highlight.g, pal->highlight.b);
        ink_fill_vtx(&v[1], d->pos[0] - r, d->pos[1] - r * 0.5f, d->pos[2] + r, pal->main.r, pal->main.g, pal->main.b);
        ink_fill_vtx(&v[2], d->pos[0] + r, d->pos[1] - r * 0.5f, d->pos[2] + r, pal->main.r, pal->main.g, pal->main.b);
        ink_fill_vtx(&v[3], d->pos[0], d->pos[1] - r * 0.5f, d->pos[2] - r, pal->dark.r, pal->dark.g, pal->dark.b);

        gSPVertex(dl++, VIRTUAL_TO_PHYSICAL(v), 4, 0);
        gSP2Triangles(dl++, 0, 1, 2, 0, 0, 2, 3, 0);
        gSP2Triangles(dl++, 0, 3, 1, 0, 1, 3, 2, 0);
    }

    gSPDisplayList(dl++, VIRTUAL_TO_PHYSICAL(sInkSolidEndDL));
    gSPEndDisplayList(dl);

    geo_append_world_display_list((void *) VIRTUAL_TO_PHYSICAL(dlHead), LAYER_OPAQUE, NULL);
}

static void ink_render_blaster(struct MarioState *m, InkPlayerState *p) {
    Vtx *verts;
    Gfx *dlHead;
    Gfx *dl;
    Mat4 modelMtx;
    Vec3f trans, handPos, gunDir;
    Vec3s rot;
    const InkTeamPalette *pal = &gInkTeamPalettes[p->teamId % MAX_INK_TEAMS];
    f32 recoilOffset = (p->recoilTimer > 0) ? ((f32) p->recoilTimer * 2.5f) : 0.0f;
    f32 distToTarget, horiz;
    s16 yaw, pitch;

    // Hide blaster completely whenever not aiming.
    if (!p->isAiming || p->isSubmerged || m->action == ACT_FIRST_PERSON
        || (m->action & ACT_FLAG_INTANGIBLE)) {
        return;
    }

    // 4 boxes x 8 verts = 32 verts; 4 boxes x 7 cmds + 3 = 31 cmds
    verts = alloc_display_list(32 * sizeof(Vtx));
    dlHead = alloc_display_list(32 * sizeof(Gfx));
    if (verts == NULL || dlHead == NULL) {
        return;
    }

    dl = dlHead;
    gSPDisplayList(dl++, VIRTUAL_TO_PHYSICAL(sInkDecalBeginDL));

    // Local space: (0, 0, 0) sits right inside Mario's closed right hand grip; +Z is barrel forward.
    // 1. Grip held in right hand (dark charcoal)
    ink_append_box_verts(verts, 0, &dl, -4.5f, -7.0f, -5.0f, 4.5f, 8.0f, 5.0f, 44, 48, 58);
    // 2. Main receiver body above hand (vibrant blaster yellow)
    ink_append_box_verts(verts, 8, &dl, -7.0f, 6.0f, -8.0f, 7.0f, 20.0f, 24.0f, 248, 208, 24);
    // 3. Top ink tank (team color)
    ink_append_box_verts(verts, 16, &dl, -5.5f, 20.0f, -5.0f, 5.5f, 32.0f, 14.0f,
                         pal->main.r, pal->main.g, pal->main.b);
    // 4. Flared nozzle pointing along +Z (orange-red)
    ink_append_box_verts(verts, 24, &dl, -6.0f, 9.0f, 24.0f, 6.0f, 19.0f, 36.0f, 255, 92, 24);

    gSPDisplayList(dl++, VIRTUAL_TO_PHYSICAL(sInkSolidEndDL));
    gSPEndDisplayList(dl);

    if (p->hasRightHandPos) {
        vec3f_copy(handPos, p->rightHandPos);
    } else {
        f32 rightX = -coss(p->aimYaw);
        f32 rightZ = sins(p->aimYaw);
        handPos[0] = m->pos[0] + rightX * 26.0f + sins(p->aimYaw) * 20.0f;
        handPos[1] = m->pos[1] + 84.0f;
        handPos[2] = m->pos[2] + rightZ * 26.0f + coss(p->aimYaw) * 20.0f;
    }

    // Orient the blaster directly from Mario's right hand toward the reticle's world target.
    vec3f_dif(gunDir, p->aimTarget, handPos);
    distToTarget = vec3f_length(gunDir);
    if (distToTarget < 100.0f) {
        yaw = p->aimYaw;
        pitch = p->aimPitch;
        gunDir[0] = sins(yaw) * coss(pitch);
        gunDir[1] = -sins(pitch);
        gunDir[2] = coss(yaw) * coss(pitch);
    } else {
        vec3f_normalize(gunDir);
        horiz = sqrtf(gunDir[0] * gunDir[0] + gunDir[2] * gunDir[2]);
        yaw = atan2s(gunDir[2], gunDir[0]);
        pitch = atan2s(horiz, -gunDir[1]);
    }

    trans[0] = handPos[0] - gunDir[0] * recoilOffset;
    trans[1] = handPos[1] - gunDir[1] * recoilOffset;
    trans[2] = handPos[2] - gunDir[2] * recoilOffset;
    vec3s_set(rot, pitch, yaw, 0);

    mtxf_rotate_zxy_and_translate(modelMtx, trans, rot);
    geo_append_world_display_list((void *) VIRTUAL_TO_PHYSICAL(dlHead), LAYER_OPAQUE, &modelMtx);
}

static void ink_render_swim_form(struct MarioState *m, InkPlayerState *p) {
    Vtx *verts;
    Gfx *dlHead;
    Gfx *dl;
    Mat4 modelMtx;
    Vec3f pos, normal, fwd, right;
    const InkTeamPalette *pal = &gInkTeamPalettes[p->teamId % MAX_INK_TEAMS];
    f32 pulse = 1.0f + 0.12f * sinf((f32) gGlobalTimer * 0.45f);
    f32 speedRatio;

    if (!p->isSubmerged) {
        return;
    }

    // 5 verts for fin + 6 verts for wake ring = 11 verts
    verts = alloc_display_list(11 * sizeof(Vtx));
    dlHead = alloc_display_list(12 * sizeof(Gfx));
    if (verts == NULL || dlHead == NULL) {
        return;
    }

    if (m->action == ACT_INK_SWIM_WALL) {
        vec3f_copy(normal, p->wallNormal);
        vec3f_normalize(normal);
        pos[0] = m->pos[0] - normal[0] * 25.0f;
        pos[1] = m->pos[1] + 40.0f - normal[1] * 25.0f;
        pos[2] = m->pos[2] - normal[2] * 25.0f;

        // Forward direction along wall up.
        vec3f_set(right, 0.0f, 1.0f, 0.0f);
        vec3f_cross(right, right, normal);
        vec3f_normalize(right);
        vec3f_cross(fwd, normal, right);
        vec3f_normalize(fwd);
        speedRatio = p->wallSwimSpeed / 36.0f;
    } else {
        if (m->floor != NULL) {
            vec3f_set(normal, m->floor->normal.x, m->floor->normal.y, m->floor->normal.z);
            vec3f_normalize(normal);
        } else {
            vec3f_set(normal, 0.0f, 1.0f, 0.0f);
        }
        pos[0] = m->pos[0] + normal[0] * 3.0f;
        pos[1] = m->pos[1] + normal[1] * 3.0f;
        pos[2] = m->pos[2] + normal[2] * 3.0f;

        vec3f_set(fwd, sins(m->faceAngle[1]), 0.0f, coss(m->faceAngle[1]));
        vec3f_cross(right, fwd, normal);
        vec3f_normalize(right);
        vec3f_cross(fwd, normal, right);
        vec3f_normalize(fwd);
        speedRatio = m->forwardVel / 54.0f;
    }

    if (speedRatio > 1.0f) {
        speedRatio = 1.0f;
    }

    // Build stylized dorsal swim fin in world coordinates around pos.
    {
        f32 finH = (26.0f + 10.0f * speedRatio) * pulse;
        f32 finL = 32.0f;
        f32 finW = 10.0f;

        // 0: fin peak, 1: front base, 2: back-left base, 3: back-right base, 4: back-top fin tip
        ink_fill_vtx(&verts[0],
                     pos[0] + normal[0] * finH - fwd[0] * 4.0f,
                     pos[1] + normal[1] * finH - fwd[1] * 4.0f,
                     pos[2] + normal[2] * finH - fwd[2] * 4.0f,
                     pal->highlight.r, pal->highlight.g, pal->highlight.b);
        ink_fill_vtx(&verts[1],
                     pos[0] + fwd[0] * finL,
                     pos[1] + fwd[1] * finL,
                     pos[2] + fwd[2] * finL,
                     pal->main.r, pal->main.g, pal->main.b);
        ink_fill_vtx(&verts[2],
                     pos[0] - fwd[0] * (finL * 0.7f) - right[0] * finW,
                     pos[1] - fwd[1] * (finL * 0.7f) - right[1] * finW,
                     pos[2] - fwd[2] * (finL * 0.7f) - right[2] * finW,
                     pal->dark.r, pal->dark.g, pal->dark.b);
        ink_fill_vtx(&verts[3],
                     pos[0] - fwd[0] * (finL * 0.7f) + right[0] * finW,
                     pos[1] - fwd[1] * (finL * 0.7f) + right[1] * finW,
                     pos[2] - fwd[2] * (finL * 0.7f) + right[2] * finW,
                     pal->dark.r, pal->dark.g, pal->dark.b);
        ink_fill_vtx(&verts[4],
                     pos[0] + normal[0] * (finH * 0.65f) - fwd[0] * (finL * 0.9f),
                     pos[1] + normal[1] * (finH * 0.65f) - fwd[1] * (finL * 0.9f),
                     pos[2] + normal[2] * (finH * 0.65f) - fwd[2] * (finL * 0.9f),
                     pal->main.r, pal->main.g, pal->main.b);

        // Surface ripple ring (verts 5..10)
        f32 ringR = (38.0f + 12.0f * speedRatio) * pulse;
        s32 k;
        ink_fill_vtx(&verts[5], pos[0] + normal[0] * 1.5f, pos[1] + normal[1] * 1.5f, pos[2] + normal[2] * 1.5f,
                     pal->highlight.r, pal->highlight.g, pal->highlight.b);
        for (k = 0; k < 5; k++) {
            f32 ang = ((f32) k / 5.0f) * 6.283185f + (f32) gGlobalTimer * 0.15f;
            f32 c = cosf(ang);
            f32 s = sinf(ang);
            ink_fill_vtx(&verts[6 + k],
                         pos[0] + (right[0] * c + fwd[0] * s) * ringR + normal[0] * 1.5f,
                         pos[1] + (right[1] * c + fwd[1] * s) * ringR + normal[1] * 1.5f,
                         pos[2] + (right[2] * c + fwd[2] * s) * ringR + normal[2] * 1.5f,
                         pal->main.r, pal->main.g, pal->main.b);
        }
    }

    dl = dlHead;
    gSPDisplayList(dl++, VIRTUAL_TO_PHYSICAL(sInkDecalBeginDL));
    gSPClearGeometryMode(dl++, G_CULL_BACK);
    gSPVertex(dl++, VIRTUAL_TO_PHYSICAL(verts), 11, 0);
    gSP2Triangles(dl++, 1, 2, 0, 0, 1, 0, 3, 0);
    gSP2Triangles(dl++, 0, 2, 4, 0, 0, 4, 3, 0);
    gSP2Triangles(dl++, 2, 3, 4, 0, 5, 6, 7, 0);
    gSP2Triangles(dl++, 5, 7, 8, 0, 5, 8, 9, 0);
    gSP2Triangles(dl++, 5, 9, 10, 0, 5, 10, 6, 0);
    gSPDisplayList(dl++, VIRTUAL_TO_PHYSICAL(sInkSolidEndDL));
    gSPEndDisplayList(dl);

    mtxf_identity(modelMtx);
    geo_append_world_display_list((void *) VIRTUAL_TO_PHYSICAL(dlHead), LAYER_OPAQUE, NULL);
}

void ink_render_world(void) {
    Vec3f camPos;

    if (gCurGraphNodeCamera != NULL) {
        vec3f_copy(camPos, gCurGraphNodeCamera->pos);
    } else {
        vec3f_copy(camPos, gMarioState->pos);
    }

    ink_render_splats(camPos);
    ink_render_projectiles_and_droplets();

    if (gMarioState != NULL && gMarioState->action != 0) {
        InkPlayerState *p = ink_get_player_state(gMarioState);
        ink_render_blaster(gMarioState, p);
        ink_render_swim_form(gMarioState, p);
    }
}

static void ink_draw_hud_rect(s32 x1, s32 y1, s32 x2, s32 y2, u16 color5551) {
    gDPPipeSync(gDisplayListHead++);
    gDPSetFillColor(gDisplayListHead++, (color5551 << 16) | color5551);
    gDPFillRectangle(gDisplayListHead++, x1, y1, x2, y2);
}

void ink_render_hud(void) {
    InkPlayerState *p = ink_get_player_state(gMarioState);
    const InkTeamPalette *pal = &gInkTeamPalettes[p->teamId % MAX_INK_TEAMS];
    s32 cx = SCREEN_WIDTH / 2;
    s32 cy = SCREEN_HEIGHT / 2;
    s32 gap;
    u16 mainCol, outlineCol;

    if (p->aimBlend <= 0.1f) {
        return;
    }

    gap = 4 + (p->recoilTimer > 0 ? 3 : 0);
    mainCol = GPACK_RGBA5551(pal->highlight.r, pal->highlight.g, pal->highlight.b, 1);
    outlineCol = GPACK_RGBA5551(16, 24, 32, 1);

    gDPPipeSync(gDisplayListHead++);
    gDPSetRenderMode(gDisplayListHead++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
    gDPSetCycleType(gDisplayListHead++, G_CYC_FILL);

    // Subtle dark backing for readability against bright sky/snow
    ink_draw_hud_rect(cx - 1, cy - 1, cx + 1, cy + 1, outlineCol);
    ink_draw_hud_rect(cx, cy, cx, cy, mainCol);

    // Top, bottom, left, right reticle ticks
    ink_draw_hud_rect(cx, cy - gap - 4, cx, cy - gap, mainCol);
    ink_draw_hud_rect(cx, cy + gap, cx, cy + gap + 4, mainCol);
    ink_draw_hud_rect(cx - gap - 5, cy, cx - gap, cy, mainCol);
    ink_draw_hud_rect(cx + gap, cy, cx + gap + 5, cy, mainCol);

    gDPPipeSync(gDisplayListHead++);
    gDPSetCycleType(gDisplayListHead++, G_CYC_1CYCLE);
}
