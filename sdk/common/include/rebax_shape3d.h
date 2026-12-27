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

#ifndef REBAX_SHAPE3D_H
#define REBAX_SHAPE3D_H

#if defined(REBAX_SHAPE3D_USE_PSX_TRIG)
#include <psxgte.h>
static inline float shape3d_sin_turns(float turns) { return (float)isin((int)(turns * 4096.0f)) / 4096.0f; }
static inline float shape3d_cos_turns(float turns) { return (float)icos((int)(turns * 4096.0f)) / 4096.0f; }
#else
#include <math.h>
static inline float shape3d_sin_turns(float turns) { return sinf(turns * 6.28318530718f); }
static inline float shape3d_cos_turns(float turns) { return cosf(turns * 6.28318530718f); }
#endif

#define SHAPE3D_CUBE      0
#define SHAPE3D_SPHERE    1
#define SHAPE3D_CYLINDER  2
#define SHAPE3D_CONE      3
#define SHAPE3D_PYRAMID   4
#define SHAPE3D_PLANE     5
#define SHAPE3D_TORUS     6
#define SHAPE3D_IMPORT    7
#define SHAPE3D_COUNT     7

#define SHAPE3D_DETAIL_MIN 3
#define SHAPE3D_DETAIL_MAX 32

static inline int shape3d_detail(int shape, int detail) {
    int minimum = shape == SHAPE3D_SPHERE ? 4 : SHAPE3D_DETAIL_MIN;
    if (detail < minimum) detail = minimum;
    if (detail > SHAPE3D_DETAIL_MAX) detail = SHAPE3D_DETAIL_MAX;
    return detail;
}

static inline void shape3d_counts(int shape, int detail, int *vertices, int *triangles, int *edges) {
    int n = shape3d_detail(shape, detail);
    int lat = n / 2 < 2 ? 2 : n / 2;
    int minor = n / 2 < 3 ? 3 : n / 2;
    switch (shape) {
        case SHAPE3D_SPHERE:   *vertices = 2 + (lat - 1) * n; *triangles = 2 * n + (lat - 2) * n * 2; *edges = (lat - 1) * n + lat * n; break;
        case SHAPE3D_CYLINDER: *vertices = 2 * n + 2; *triangles = 4 * n; *edges = 3 * n; break;
        case SHAPE3D_CONE:     *vertices = n + 2; *triangles = 2 * n; *edges = 2 * n; break;
        case SHAPE3D_PYRAMID:  *vertices = 5; *triangles = 6; *edges = 8; break;
        case SHAPE3D_PLANE:    *vertices = 4; *triangles = 4; *edges = 4; break;
        case SHAPE3D_TORUS:    *vertices = n * minor; *triangles = n * minor * 2; *edges = n * minor * 2; break;
        default:               *vertices = 8; *triangles = 12; *edges = 12; break;
    }
}

static inline void shape3d_put_vertex(float *v, int index, float x, float y, float z) {
    v[index * 3] = x; v[index * 3 + 1] = y; v[index * 3 + 2] = z;
}

static inline void shape3d_put_triangle(const float *v, unsigned short *t, int *count, int a, int b, int c,
                                        float cx, float cy, float cz) {
    float ax = v[b * 3] - v[a * 3], ay = v[b * 3 + 1] - v[a * 3 + 1], az = v[b * 3 + 2] - v[a * 3 + 2];
    float bx = v[c * 3] - v[a * 3], by = v[c * 3 + 1] - v[a * 3 + 1], bz = v[c * 3 + 2] - v[a * 3 + 2];
    float nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
    float mx = (v[a * 3] + v[b * 3] + v[c * 3]) / 3.0f - cx;
    float my = (v[a * 3 + 1] + v[b * 3 + 1] + v[c * 3 + 1]) / 3.0f - cy;
    float mz = (v[a * 3 + 2] + v[b * 3 + 2] + v[c * 3 + 2]) / 3.0f - cz;
    int k = *count * 3;
    if (nx * mx + ny * my + nz * mz < 0.0f) { int s = b; b = c; c = s; }
    t[k] = (unsigned short)a; t[k + 1] = (unsigned short)b; t[k + 2] = (unsigned short)c;
    (*count)++;
}

static inline void shape3d_put_edge(unsigned short *e, int *count, int a, int b) {
    e[*count * 2] = (unsigned short)a; e[*count * 2 + 1] = (unsigned short)b;
    (*count)++;
}

static inline void shape3d_build(int shape, int detail, float *v, unsigned short *t, unsigned short *e) {
    int n = shape3d_detail(shape, detail);
    int tc = 0, ec = 0;
    if (shape == SHAPE3D_SPHERE) {
        int lat = n / 2 < 2 ? 2 : n / 2;
        int row, i, vi = 0;
        shape3d_put_vertex(v, vi++, 0.0f, 0.5f, 0.0f);
        for (row = 1; row < lat; row++) {
            float theta = (float)row / (float)(2 * lat);
            for (i = 0; i < n; i++) {
                float phi = (float)i / (float)n;
                shape3d_put_vertex(v, vi++, 0.5f * shape3d_sin_turns(theta) * shape3d_cos_turns(phi), 0.5f * shape3d_cos_turns(theta), 0.5f * shape3d_sin_turns(theta) * shape3d_sin_turns(phi));
            }
        }
        shape3d_put_vertex(v, vi++, 0.0f, -0.5f, 0.0f);
        for (i = 0; i < n; i++) {
            shape3d_put_triangle(v, t, &tc, 0, 1 + i, 1 + (i + 1) % n, 0, 0, 0);
            shape3d_put_edge(e, &ec, 0, 1 + i);
        }
        for (row = 0; row < lat - 2; row++) {
            for (i = 0; i < n; i++) {
                int a = 1 + row * n + i, b = 1 + row * n + (i + 1) % n, c = a + n, d = b + n;
                shape3d_put_triangle(v, t, &tc, a, c, d, 0, 0, 0);
                shape3d_put_triangle(v, t, &tc, a, d, b, 0, 0, 0);
                shape3d_put_edge(e, &ec, a, c);
            }
        }
        for (row = 0; row < lat - 1; row++)
            for (i = 0; i < n; i++) shape3d_put_edge(e, &ec, 1 + row * n + i, 1 + row * n + (i + 1) % n);
        for (i = 0; i < n; i++) {
            int a = 1 + (lat - 2) * n + i, b = 1 + (lat - 2) * n + (i + 1) % n;
            shape3d_put_triangle(v, t, &tc, a, vi - 1, b, 0, 0, 0);
            shape3d_put_edge(e, &ec, a, vi - 1);
        }
    } else if (shape == SHAPE3D_CYLINDER) {
        int i;
        for (i = 0; i < n; i++) {
            float phi = (float)i / (float)n;
            shape3d_put_vertex(v, i, 0.5f * shape3d_cos_turns(phi), -0.5f, 0.5f * shape3d_sin_turns(phi));
            shape3d_put_vertex(v, n + i, 0.5f * shape3d_cos_turns(phi), 0.5f, 0.5f * shape3d_sin_turns(phi));
        }
        shape3d_put_vertex(v, 2 * n, 0.0f, -0.5f, 0.0f);
        shape3d_put_vertex(v, 2 * n + 1, 0.0f, 0.5f, 0.0f);
        for (i = 0; i < n; i++) {
            int j = (i + 1) % n;
            shape3d_put_triangle(v, t, &tc, i, j, n + j, 0, 0, 0);
            shape3d_put_triangle(v, t, &tc, i, n + j, n + i, 0, 0, 0);
            shape3d_put_triangle(v, t, &tc, 2 * n, j, i, 0, 0, 0);
            shape3d_put_triangle(v, t, &tc, 2 * n + 1, n + i, n + j, 0, 0, 0);
            shape3d_put_edge(e, &ec, i, j);
            shape3d_put_edge(e, &ec, n + i, n + j);
            shape3d_put_edge(e, &ec, i, n + i);
        }
    } else if (shape == SHAPE3D_CONE) {
        int i;
        for (i = 0; i < n; i++) {
            float phi = (float)i / (float)n;
            shape3d_put_vertex(v, i, 0.5f * shape3d_cos_turns(phi), -0.5f, 0.5f * shape3d_sin_turns(phi));
        }
        shape3d_put_vertex(v, n, 0.0f, 0.5f, 0.0f);
        shape3d_put_vertex(v, n + 1, 0.0f, -0.5f, 0.0f);
        for (i = 0; i < n; i++) {
            int j = (i + 1) % n;
            shape3d_put_triangle(v, t, &tc, i, j, n, 0, 0, 0);
            shape3d_put_triangle(v, t, &tc, n + 1, j, i, 0, 0, 0);
            shape3d_put_edge(e, &ec, i, j);
            shape3d_put_edge(e, &ec, i, n);
        }
    } else if (shape == SHAPE3D_PYRAMID) {
        shape3d_put_vertex(v, 0, -0.5f, -0.5f, -0.5f);
        shape3d_put_vertex(v, 1, 0.5f, -0.5f, -0.5f);
        shape3d_put_vertex(v, 2, 0.5f, -0.5f, 0.5f);
        shape3d_put_vertex(v, 3, -0.5f, -0.5f, 0.5f);
        shape3d_put_vertex(v, 4, 0.0f, 0.5f, 0.0f);
        shape3d_put_triangle(v, t, &tc, 0, 1, 4, 0, 0, 0);
        shape3d_put_triangle(v, t, &tc, 1, 2, 4, 0, 0, 0);
        shape3d_put_triangle(v, t, &tc, 2, 3, 4, 0, 0, 0);
        shape3d_put_triangle(v, t, &tc, 3, 0, 4, 0, 0, 0);
        shape3d_put_triangle(v, t, &tc, 0, 3, 2, 0, 0, 0);
        shape3d_put_triangle(v, t, &tc, 0, 2, 1, 0, 0, 0);
        shape3d_put_edge(e, &ec, 0, 1); shape3d_put_edge(e, &ec, 1, 2);
        shape3d_put_edge(e, &ec, 2, 3); shape3d_put_edge(e, &ec, 3, 0);
        shape3d_put_edge(e, &ec, 0, 4); shape3d_put_edge(e, &ec, 1, 4);
        shape3d_put_edge(e, &ec, 2, 4); shape3d_put_edge(e, &ec, 3, 4);
    } else if (shape == SHAPE3D_PLANE) {
        shape3d_put_vertex(v, 0, -0.5f, 0.0f, -0.5f);
        shape3d_put_vertex(v, 1, 0.5f, 0.0f, -0.5f);
        shape3d_put_vertex(v, 2, 0.5f, 0.0f, 0.5f);
        shape3d_put_vertex(v, 3, -0.5f, 0.0f, 0.5f);
        t[0] = 0; t[1] = 3; t[2] = 2; t[3] = 0; t[4] = 2; t[5] = 1;
        t[6] = 0; t[7] = 2; t[8] = 3; t[9] = 0; t[10] = 1; t[11] = 2;
        tc = 4;
        shape3d_put_edge(e, &ec, 0, 1); shape3d_put_edge(e, &ec, 1, 2);
        shape3d_put_edge(e, &ec, 2, 3); shape3d_put_edge(e, &ec, 3, 0);
    } else if (shape == SHAPE3D_TORUS) {
        int minor = n / 2 < 3 ? 3 : n / 2;
        int i, j;
        for (i = 0; i < n; i++) {
            float a = (float)i / (float)n;
            for (j = 0; j < minor; j++) {
                float b = (float)j / (float)minor;
                float ring = 0.35f + 0.15f * shape3d_cos_turns(b);
                shape3d_put_vertex(v, i * minor + j, ring * shape3d_cos_turns(a), 0.15f * shape3d_sin_turns(b), ring * shape3d_sin_turns(a));
            }
        }
        for (i = 0; i < n; i++) {
            float a = (float)i / (float)n;
            for (j = 0; j < minor; j++) {
                int i2 = (i + 1) % n, j2 = (j + 1) % minor;
                int p = i * minor + j, q = i2 * minor + j, r = i2 * minor + j2, s = i * minor + j2;
                float cx = 0.35f * shape3d_cos_turns(a), cz = 0.35f * shape3d_sin_turns(a);
                shape3d_put_triangle(v, t, &tc, p, q, r, cx, 0.0f, cz);
                shape3d_put_triangle(v, t, &tc, p, r, s, cx, 0.0f, cz);
                shape3d_put_edge(e, &ec, p, q);
                shape3d_put_edge(e, &ec, p, s);
            }
        }
    } else {
        int i;
        for (i = 0; i < 8; i++)
            shape3d_put_vertex(v, i, (i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f, (i & 4) ? 0.5f : -0.5f);
        {
            static const unsigned char faces[6][4] = { {4, 5, 7, 6}, {1, 0, 2, 3}, {5, 1, 3, 7}, {0, 4, 6, 2}, {2, 6, 7, 3}, {0, 1, 5, 4} };
            for (i = 0; i < 6; i++) {
                shape3d_put_triangle(v, t, &tc, faces[i][0], faces[i][1], faces[i][2], 0, 0, 0);
                shape3d_put_triangle(v, t, &tc, faces[i][0], faces[i][2], faces[i][3], 0, 0, 0);
            }
        }
        shape3d_put_edge(e, &ec, 0, 1); shape3d_put_edge(e, &ec, 1, 5);
        shape3d_put_edge(e, &ec, 5, 4); shape3d_put_edge(e, &ec, 4, 0);
        shape3d_put_edge(e, &ec, 2, 3); shape3d_put_edge(e, &ec, 3, 7);
        shape3d_put_edge(e, &ec, 7, 6); shape3d_put_edge(e, &ec, 6, 2);
        shape3d_put_edge(e, &ec, 0, 2); shape3d_put_edge(e, &ec, 1, 3);
        shape3d_put_edge(e, &ec, 5, 7); shape3d_put_edge(e, &ec, 4, 6);
    }
}


typedef struct {
    int vertex_count;
    int triangle_count;
    int edge_count;
    const float *vertices;
    const unsigned short *triangles;
    const unsigned short *edges;
    const float *uvs;
} rebax_model_t;

static inline void shape3d_model_counts(const rebax_model_t *model, int *vertices, int *triangles, int *edges) {
    *vertices = model->vertex_count; *triangles = model->triangle_count; *edges = model->edge_count;
}

static inline void shape3d_build_model(const rebax_model_t *model, float *v, unsigned short *t, unsigned short *e) {
    int i;
    for (i = 0; i < model->vertex_count * 3; i++) v[i] = model->vertices[i];
    for (i = 0; i < model->triangle_count * 3; i++) t[i] = model->triangles[i];
    for (i = 0; i < model->edge_count * 2; i++) e[i] = model->edges[i];
}

static inline float shape3d_abs(float x) { return x < 0.0f ? -x : x; }

static inline float shape3d_root(float x) {
    float r;
    int i;
    if (x <= 0.0f) return 0.0f;
    r = x > 1.0f ? x * 0.5f : 1.0f;
    for (i = 0; i < 6; i++) r = 0.5f * (r + x / r);
    return r;
}

static inline float shape3d_atan2_turns(float y, float x) {
    float ax = shape3d_abs(x), ay = shape3d_abs(y), r, a;
    if (ax == 0.0f && ay == 0.0f) return 0.0f;
    if (ax >= ay) { r = ay / ax; a = r * (0.9724f - 0.1919f * r * r); }
    else { r = ax / ay; a = 1.5707963f - r * (0.9724f - 0.1919f * r * r); }
    if (x < 0.0f) a = 3.1415927f - a;
    if (y < 0.0f) a = -a;
    return a * 0.15915494f;
}

static inline void shape3d_planar_uv(const float *p, float nx, float ny, float nz, float *u, float *w) {
    float ax = shape3d_abs(nx), ay = shape3d_abs(ny), az = shape3d_abs(nz);
    if (ay >= ax && ay >= az) { *u = p[0] + 0.5f; *w = ny > 0.0f ? p[2] + 0.5f : 0.5f - p[2]; }
    else if (ax >= az) { *u = nx > 0.0f ? 0.5f - p[2] : p[2] + 0.5f; *w = 0.5f - p[1]; }
    else { *u = nz > 0.0f ? p[0] + 0.5f : 0.5f - p[0]; *w = 0.5f - p[1]; }
}

static inline void shape3d_corner_uvs(int shape, const float *v, const unsigned short *t, int triangle_count, float *uv) {
    int i, c;
    for (i = 0; i < triangle_count; i++) {
        const float *p[3];
        float ax, ay, az, bx, by, bz, nx, ny, nz;
        float *out = uv + i * 6;
        for (c = 0; c < 3; c++) p[c] = v + t[i * 3 + c] * 3;
        ax = p[1][0] - p[0][0]; ay = p[1][1] - p[0][1]; az = p[1][2] - p[0][2];
        bx = p[2][0] - p[0][0]; by = p[2][1] - p[0][1]; bz = p[2][2] - p[0][2];
        nx = ay * bz - az * by; ny = az * bx - ax * bz; nz = ax * by - ay * bx;
        if (shape == SHAPE3D_CUBE || shape == SHAPE3D_PYRAMID || shape == SHAPE3D_PLANE ||
            ((shape == SHAPE3D_CYLINDER || shape == SHAPE3D_CONE) && shape3d_abs(ny) > 0.9f * shape3d_root(nx * nx + ny * ny + nz * nz))) {
            for (c = 0; c < 3; c++) shape3d_planar_uv(p[c], nx, ny, nz, &out[c * 2], &out[c * 2 + 1]);
        } else {
            float lo_u = 2.0f, hi_u = -2.0f, lo_v = 2.0f, hi_v = -2.0f;
            int pole[3];
            for (c = 0; c < 3; c++) {
                float radius = shape3d_root(p[c][0] * p[c][0] + p[c][2] * p[c][2]);
                pole[c] = radius < 0.0001f;
                if (pole[c]) { out[c * 2] = 0.0f; out[c * 2 + 1] = 0.5f - p[c][1]; continue; }
                out[c * 2] = shape3d_atan2_turns(p[c][2], p[c][0]) + 0.5f;
                out[c * 2 + 1] = shape == SHAPE3D_TORUS ? shape3d_atan2_turns(p[c][1], radius - 0.35f) + 0.5f : 0.5f - p[c][1];
                if (out[c * 2] < lo_u) lo_u = out[c * 2];
                if (out[c * 2] > hi_u) hi_u = out[c * 2];
                if (out[c * 2 + 1] < lo_v) lo_v = out[c * 2 + 1];
                if (out[c * 2 + 1] > hi_v) hi_v = out[c * 2 + 1];
            }
            if (hi_u - lo_u > 0.5f)
                for (c = 0; c < 3; c++) if (!pole[c] && out[c * 2] < 0.5f) out[c * 2] += 1.0f;
            if (shape == SHAPE3D_TORUS && hi_v - lo_v > 0.5f)
                for (c = 0; c < 3; c++) if (!pole[c] && out[c * 2 + 1] < 0.5f) out[c * 2 + 1] += 1.0f;
            for (c = 0; c < 3; c++) {
                if (!pole[c]) continue;
                {
                    float sum = 0.0f;
                    int n = 0, k;
                    for (k = 0; k < 3; k++) if (!pole[k]) { sum += out[k * 2]; n++; }
                    out[c * 2] = n > 0 ? sum / (float)n : 0.0f;
                }
            }
        }
    }
}

static inline void shape3d_rotation(float rx, float ry, float rz, float m[9]) {
    float sx = shape3d_sin_turns(rx / 6.28318530718f), cx = shape3d_cos_turns(rx / 6.28318530718f);
    float sy = shape3d_sin_turns(ry / 6.28318530718f), cy = shape3d_cos_turns(ry / 6.28318530718f);
    float sz = shape3d_sin_turns(rz / 6.28318530718f), cz = shape3d_cos_turns(rz / 6.28318530718f);
    m[0] = cz * cy; m[1] = cz * sy * sx - sz * cx; m[2] = cz * sy * cx + sz * sx;
    m[3] = sz * cy; m[4] = sz * sy * sx + cz * cx; m[5] = sz * sy * cx - cz * sx;
    m[6] = -sy;     m[7] = cy * sx;                m[8] = cy * cx;
}

#endif
