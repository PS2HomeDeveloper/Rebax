/*
 *  ____  _____ ____    _    __  __
 * |  _ \| ____| __ )  / \   \ \/ /
 * | |_) |  _| |  _ \ / _ \   \  /
 * |  _ <| |___| |_) / ___ \  /  \
 * |_| \_\_____|____/_/   \_\/_/\_\
 *
 * Rebax Engine
 * Copyright (c) 2026 PS2HomeDeveloper
 *
 * Licensed under the MIT License.
 * See the LICENSE file for details.
 */

#ifndef REBAX_SHAPE3D_CLIP_H
#define REBAX_SHAPE3D_CLIP_H

#include <math.h>

#define SHAPE3D_LIGHT_X 0.349f
#define SHAPE3D_LIGHT_Y 0.848f
#define SHAPE3D_LIGHT_Z 0.399f

typedef struct {
    float x, y, z, u, v;
} shape3d_clipv_t;

typedef struct {
    float focal;
    float center_x;
    float center_y;
    float half_w;
    float half_h;
    float near_plane;
} shape3d_screen_t;

static inline void shape3d_view_basis(const float m[9], float right[3], float up[3], float back[3]) {
    int i;
    for (i = 0; i < 3; i++) {
        right[i] = m[i * 3];
        up[i] = m[i * 3 + 1];
        back[i] = m[i * 3 + 2];
    }
}

static inline void shape3d_light_view(const float right[3], const float up[3], const float back[3], float out[3]) {
    out[0] = SHAPE3D_LIGHT_X * right[0] + SHAPE3D_LIGHT_Y * right[1] + SHAPE3D_LIGHT_Z * right[2];
    out[1] = SHAPE3D_LIGHT_X * up[0] + SHAPE3D_LIGHT_Y * up[1] + SHAPE3D_LIGHT_Z * up[2];
    out[2] = SHAPE3D_LIGHT_X * back[0] + SHAPE3D_LIGHT_Y * back[1] + SHAPE3D_LIGHT_Z * back[2];
}

static inline void shape3d_project(const shape3d_screen_t *screen, const shape3d_clipv_t *v, float *sx, float *sy) {
    float depth = -v->z;
    *sx = screen->center_x + v->x * screen->focal / depth;
    *sy = screen->center_y - v->y * screen->focal / depth;
}

static inline int shape3d_face(const float *va, const float *vb, const float *vc, const float light[3],
                               float near_plane, float *shade, float *depth) {
    float ex = vb[0] - va[0], ey = vb[1] - va[1], ez = vb[2] - va[2];
    float fx = vc[0] - va[0], fy = vc[1] - va[1], fz = vc[2] - va[2];
    float nx = ey * fz - ez * fy, ny = ez * fx - ex * fz, nz = ex * fy - ey * fx;
    float length, lit, za, zb, zc;
    if (va[2] >= -near_plane && vb[2] >= -near_plane && vc[2] >= -near_plane) return 0;
    if (nx * va[0] + ny * va[1] + nz * va[2] >= 0.0f) return 0;
    length = sqrtf(nx * nx + ny * ny + nz * nz);
    if (length < 0.000001f) return 0;
    lit = (nx * light[0] + ny * light[1] + nz * light[2]) / length;
    *shade = 0.35f + 0.65f * (lit > 0.0f ? lit : 0.0f);
    za = va[2] < -near_plane ? va[2] : -near_plane;
    zb = vb[2] < -near_plane ? vb[2] : -near_plane;
    zc = vc[2] < -near_plane ? vc[2] : -near_plane;
    *depth = (za + zb + zc) / 3.0f;
    return 1;
}

static inline int shape3d_clip_near(const shape3d_clipv_t in[3], shape3d_clipv_t out[4], float near_plane) {
    float limit = -near_plane;
    int count = 0, i;
    for (i = 0; i < 3; i++) {
        const shape3d_clipv_t *a = &in[i], *b = &in[(i + 1) % 3];
        int a_front = a->z < limit, b_front = b->z < limit;
        if (a_front) out[count++] = *a;
        if (a_front != b_front) {
            float t = (limit - a->z) / (b->z - a->z);
            shape3d_clipv_t c;
            c.x = a->x + (b->x - a->x) * t;
            c.y = a->y + (b->y - a->y) * t;
            c.z = limit;
            c.u = a->u + (b->u - a->u) * t;
            c.v = a->v + (b->v - a->v) * t;
            out[count++] = c;
        }
    }
    return count;
}

static inline int shape3d_clip_edge(shape3d_clipv_t *p, shape3d_clipv_t *q, float near_plane) {
    float limit = -near_plane;
    int p_front = p->z < limit, q_front = q->z < limit;
    if (!p_front && !q_front) return 0;
    if (p_front && q_front) return 1;
    {
        shape3d_clipv_t *behind = p_front ? q : p, *front = p_front ? p : q;
        float t = (limit - behind->z) / (front->z - behind->z);
        behind->x += (front->x - behind->x) * t;
        behind->y += (front->y - behind->y) * t;
        behind->z = limit;
    }
    return 1;
}

#endif
