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

static inline void shape3d_rotation(float rx, float ry, float rz, float m[9]) {
    float sx = shape3d_sin_turns(rx / 6.28318530718f), cx = shape3d_cos_turns(rx / 6.28318530718f);
    float sy = shape3d_sin_turns(ry / 6.28318530718f), cy = shape3d_cos_turns(ry / 6.28318530718f);
    float sz = shape3d_sin_turns(rz / 6.28318530718f), cz = shape3d_cos_turns(rz / 6.28318530718f);
    m[0] = cz * cy; m[1] = cz * sy * sx - sz * cx; m[2] = cz * sy * cx + sz * sx;
    m[3] = sz * cy; m[4] = sz * sy * sx + cz * cx; m[5] = sz * sy * cx - cz * sx;
    m[6] = -sy;     m[7] = cy * sx;                m[8] = cy * cx;
}

#endif
