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

#ifndef REBAX_SHAPE3D_TEX_H
#define REBAX_SHAPE3D_TEX_H

#include <stdlib.h>
#include <string.h>
#include "rebax_shape3d_clip.h"

#define SHAPE3D_BATCH_START 3072
#define SHAPE3D_BATCH_MAX 240000
#define SHAPE3D_SPLIT_PIXELS 24.0f
#define SHAPE3D_SPLIT_ERROR_PIXELS 1.5f
#define SHAPE3D_SPLIT_LEVELS 10
#define SHAPE3D_SEAM_PIXELS 0.7f

typedef struct {
    float *xy;
    float *uv;
    unsigned char *rgba;
    int count;
    int capacity;
} shape3d_batch_t;

static inline void shape3d_batch_free(shape3d_batch_t *batch) {
    free(batch->xy);
    free(batch->uv);
    free(batch->rgba);
    batch->xy = NULL;
    batch->uv = NULL;
    batch->rgba = NULL;
    batch->count = batch->capacity = 0;
}

static inline int shape3d_batch_reserve(shape3d_batch_t *batch, int extra) {
    int cap = batch->capacity > 0 ? batch->capacity : SHAPE3D_BATCH_START;
    float *xy, *uv;
    unsigned char *rgba;
    if (batch->count + extra <= batch->capacity) return 1;
    while (cap < batch->count + extra) cap *= 2;
    if (cap > SHAPE3D_BATCH_MAX) return 0;
    xy = (float *)realloc(batch->xy, sizeof(float) * 2 * (size_t)cap);
    if (xy == NULL) return 0;
    batch->xy = xy;
    uv = (float *)realloc(batch->uv, sizeof(float) * 2 * (size_t)cap);
    if (uv == NULL) return 0;
    batch->uv = uv;
    rgba = (unsigned char *)realloc(batch->rgba, 4 * (size_t)cap);
    if (rgba == NULL) return 0;
    batch->rgba = rgba;
    batch->capacity = cap;
    return 1;
}

static inline shape3d_clipv_t shape3d_middle(const shape3d_clipv_t *a, const shape3d_clipv_t *b) {
    shape3d_clipv_t m;
    m.x = (a->x + b->x) * 0.5f;
    m.y = (a->y + b->y) * 0.5f;
    m.z = (a->z + b->z) * 0.5f;
    m.u = (a->u + b->u) * 0.5f;
    m.v = (a->v + b->v) * 0.5f;
    return m;
}

static inline void shape3d_emit_textured(shape3d_batch_t *batch, const shape3d_screen_t *screen, const shape3d_clipv_t t[3],
                                         const unsigned char rgb[3], int level) {
    float sx[3], sy[3], near_depth, far_depth, widest = 0.0f;
    float reach_x, reach_y;
    int k;
    for (k = 0; k < 3; k++) shape3d_project(screen, &t[k], &sx[k], &sy[k]);
    near_depth = far_depth = -t[0].z;
    for (k = 1; k < 3; k++) {
        float depth = -t[k].z;
        if (depth < near_depth) near_depth = depth;
        if (depth > far_depth) far_depth = depth;
    }
    for (k = 0; k < 3; k++) {
        int n = (k + 1) % 3;
        float edge = fabsf(sx[n] - sx[k]) + fabsf(sy[n] - sy[k]);
        if (edge > widest) widest = edge;
    }
    reach_x = (screen->half_w > 1.0f ? screen->half_w : screen->focal * 4.0f) + 64.0f;
    reach_y = (screen->half_h > 1.0f ? screen->half_h : screen->focal * 4.0f) + 64.0f;
    if ((sx[0] < screen->center_x - reach_x && sx[1] < screen->center_x - reach_x && sx[2] < screen->center_x - reach_x) ||
        (sx[0] > screen->center_x + reach_x && sx[1] > screen->center_x + reach_x && sx[2] > screen->center_x + reach_x) ||
        (sy[0] < screen->center_y - reach_y && sy[1] < screen->center_y - reach_y && sy[2] < screen->center_y - reach_y) ||
        (sy[0] > screen->center_y + reach_y && sy[1] > screen->center_y + reach_y && sy[2] > screen->center_y + reach_y)) return;
    if (level < SHAPE3D_SPLIT_LEVELS && widest > SHAPE3D_SPLIT_PIXELS &&
        widest * (far_depth / near_depth - 1.0f) > SHAPE3D_SPLIT_ERROR_PIXELS && batch->count + 12 <= SHAPE3D_BATCH_MAX) {
        shape3d_clipv_t m01 = shape3d_middle(&t[0], &t[1]), m12 = shape3d_middle(&t[1], &t[2]), m20 = shape3d_middle(&t[2], &t[0]);
        shape3d_clipv_t a[3], b[3], c[3], d[3];
        a[0] = t[0]; a[1] = m01; a[2] = m20;
        b[0] = m01; b[1] = t[1]; b[2] = m12;
        c[0] = m20; c[1] = m12; c[2] = t[2];
        d[0] = m01; d[1] = m12; d[2] = m20;
        shape3d_emit_textured(batch, screen, a, rgb, level + 1);
        shape3d_emit_textured(batch, screen, b, rgb, level + 1);
        shape3d_emit_textured(batch, screen, c, rgb, level + 1);
        shape3d_emit_textured(batch, screen, d, rgb, level + 1);
        return;
    }
    if (!shape3d_batch_reserve(batch, 3)) return;
    if (level > 0) {
        float mx = (sx[0] + sx[1] + sx[2]) / 3.0f, my = (sy[0] + sy[1] + sy[2]) / 3.0f;
        for (k = 0; k < 3; k++) {
            float dx = sx[k] - mx, dy = sy[k] - my, length = sqrtf(dx * dx + dy * dy);
            if (length > 0.001f) {
                sx[k] += dx / length * SHAPE3D_SEAM_PIXELS;
                sy[k] += dy / length * SHAPE3D_SEAM_PIXELS;
            }
        }
    }
    for (k = 0; k < 3; k++) {
        int o = batch->count + k;
        batch->xy[o * 2] = sx[k];
        batch->xy[o * 2 + 1] = sy[k];
        batch->uv[o * 2] = t[k].u;
        batch->uv[o * 2 + 1] = t[k].v;
        batch->rgba[o * 4] = rgb[0];
        batch->rgba[o * 4 + 1] = rgb[1];
        batch->rgba[o * 4 + 2] = rgb[2];
        batch->rgba[o * 4 + 3] = 255;
    }
    batch->count += 3;
}

static inline void shape3d_batch_triangle(shape3d_batch_t *batch, const shape3d_screen_t *screen, const float *va, const float *vb,
                                          const float *vc, const float *uv, const unsigned char rgb[3]) {
    float lo_u = uv[0] < uv[2] ? (uv[0] < uv[4] ? uv[0] : uv[4]) : (uv[2] < uv[4] ? uv[2] : uv[4]);
    float lo_v = uv[1] < uv[3] ? (uv[1] < uv[5] ? uv[1] : uv[5]) : (uv[3] < uv[5] ? uv[3] : uv[5]);
    float shift_u = floorf(lo_u), shift_v = floorf(lo_v);
    const float *corner[3];
    shape3d_clipv_t in[3], out[4];
    int k, n;
    corner[0] = va;
    corner[1] = vb;
    corner[2] = vc;
    for (k = 0; k < 3; k++) {
        in[k].x = corner[k][0];
        in[k].y = corner[k][1];
        in[k].z = corner[k][2];
        in[k].u = (uv[k * 2] - shift_u) * 0.5f;
        in[k].v = (uv[k * 2 + 1] - shift_v) * 0.5f;
    }
    n = shape3d_clip_near(in, out, screen->near_plane);
    for (k = 1; k + 1 < n; k++) {
        shape3d_clipv_t tri[3];
        tri[0] = out[0];
        tri[1] = out[k];
        tri[2] = out[k + 1];
        shape3d_emit_textured(batch, screen, tri, rgb, 0);
    }
}

static inline unsigned char *shape3d_bake_tiles(const unsigned char *source, int width, int height, float tile_x, float tile_y,
                                                float offset_x, float offset_y, int *baked_width, int *baked_height) {
    float repeat_x = tile_x < 0.01f ? 0.01f : tile_x, repeat_y = tile_y < 0.01f ? 0.01f : tile_y;
    int out_w = width * (repeat_x > 1.0f ? (int)ceilf(repeat_x) : 1);
    int out_h = height * (repeat_y > 1.0f ? (int)ceilf(repeat_y) : 1);
    unsigned char *pixels;
    int x, y;
    if (out_w > 1024) out_w = 1024;
    if (out_h > 1024) out_h = 1024;
    pixels = (unsigned char *)malloc((size_t)out_w * 2 * (size_t)out_h * 2 * 4);
    if (pixels == NULL) return NULL;
    for (y = 0; y < out_h * 2; y++) {
        float v = ((float)(y % out_h) + 0.5f) / (float)out_h * repeat_y + offset_y;
        int sy;
        v -= floorf(v);
        sy = (int)(v * (float)height);
        if (sy >= height) sy = height - 1;
        for (x = 0; x < out_w * 2; x++) {
            float u = ((float)(x % out_w) + 0.5f) / (float)out_w * repeat_x + offset_x;
            int sx;
            u -= floorf(u);
            sx = (int)(u * (float)width);
            if (sx >= width) sx = width - 1;
            memcpy(pixels + ((size_t)y * (size_t)out_w * 2 + (size_t)x) * 4, source + ((size_t)sy * (size_t)width + (size_t)sx) * 4, 4);
        }
    }
    *baked_width = out_w * 2;
    *baked_height = out_h * 2;
    return pixels;
}

#endif
