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
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include <math.h>

#include "editor/ui/vector_draw.h"
#include "platform/common/window.h"

#define VD_MAX_VERTICES 24000
#define VD_MAX_INDICES  72000
#define VD_PI 3.14159265358979323846f

static float g_xy[VD_MAX_VERTICES * 2];
static unsigned char g_rgba[VD_MAX_VERTICES * 4];
static int g_indices[VD_MAX_INDICES];
static int g_vertex_count = 0;
static int g_index_count = 0;
static int g_depth = 0;

static void flush(void) {
    if (g_index_count >= 3) window_draw_triangles(g_xy, g_rgba, g_vertex_count, g_indices, g_index_count);
    g_vertex_count = 0;
    g_index_count = 0;
}

void vd_begin(void) { g_depth++; }

void vd_end(void) {
    if (g_depth > 0) g_depth--;
    if (g_depth == 0) flush();
}

static int reserve(int vertices, int indices) {
    if (g_vertex_count + vertices > VD_MAX_VERTICES || g_index_count + indices > VD_MAX_INDICES) flush();
    return vertices <= VD_MAX_VERTICES && indices <= VD_MAX_INDICES;
}

static int add_vertex(float x, float y, int r, int g, int b, float alpha) {
    int i = g_vertex_count++;
    if (alpha < 0.0f) alpha = 0.0f;
    if (alpha > 1.0f) alpha = 1.0f;
    g_xy[i * 2] = x;
    g_xy[i * 2 + 1] = y;
    g_rgba[i * 4] = (unsigned char)r;
    g_rgba[i * 4 + 1] = (unsigned char)g;
    g_rgba[i * 4 + 2] = (unsigned char)b;
    g_rgba[i * 4 + 3] = (unsigned char)(alpha * 255.0f + 0.5f);
    return i;
}

static void add_triangle(int a, int b, int c) {
    g_indices[g_index_count++] = a;
    g_indices[g_index_count++] = b;
    g_indices[g_index_count++] = c;
}

static void add_quad(int a, int b, int c, int d) {
    add_triangle(a, b, c);
    add_triangle(a, c, d);
}

void vd_line_fade(float x0, float y0, float a0, float x1, float y1, float a1, float thickness, int r, int g, int b) {
    float dx = x1 - x0, dy = y1 - y0;
    float length = sqrtf(dx * dx + dy * dy);
    if (length < 0.01f || thickness <= 0.0f) return;
    if (!reserve(8, 18)) return;
    float ux = dx / length, uy = dy / length;
    float nx = -uy, ny = ux;
    float inner = thickness * 0.5f - 0.5f;
    float outer = thickness * 0.5f + 0.5f;
    float peak = thickness < 1.0f ? thickness : 1.0f;
    if (inner < 0.0f) inner = 0.0f;
    const float offsets[4] = { -outer, -inner, inner, outer };
    const float levels[4] = { 0.0f, peak, peak, 0.0f };
    int first = g_vertex_count;
    for (int end = 0; end < 2; end++) {
        float px = end == 0 ? x0 : x1, py = end == 0 ? y0 : y1;
        float a = end == 0 ? a0 : a1;
        for (int k = 0; k < 4; k++)
            add_vertex(px + nx * offsets[k], py + ny * offsets[k], r, g, b, a * levels[k]);
    }
    for (int k = 0; k < 3; k++) add_quad(first + k, first + k + 1, first + 4 + k + 1, first + 4 + k);
}

void vd_line(float x0, float y0, float x1, float y1, float thickness, int r, int g, int b, float alpha) {
    vd_line_fade(x0, y0, alpha, x1, y1, alpha, thickness, r, g, b);
    if (g_depth == 0) flush();
}

void vd_triangle_flat(float x0, float y0, float x1, float y1, float x2, float y2, int r, int g, int b, float alpha) {
    if (!reserve(3, 3)) return;
    int a = add_vertex(x0, y0, r, g, b, alpha);
    int bb = add_vertex(x1, y1, r, g, b, alpha);
    int c = add_vertex(x2, y2, r, g, b, alpha);
    add_triangle(a, bb, c);
    if (g_depth == 0) flush();
}

void vd_triangle(float x0, float y0, float x1, float y1, float x2, float y2, int r, int g, int b, float alpha) {
    float px[3] = { x0, x1, x2 }, py[3] = { y0, y1, y2 };
    float cx = (x0 + x1 + x2) / 3.0f, cy = (y0 + y1 + y2) / 3.0f;
    float nx[3], ny[3];
    if (!reserve(6, 21)) return;
    for (int i = 0; i < 3; i++) {
        int j = (i + 1) % 3;
        float ex = px[j] - px[i], ey = py[j] - py[i];
        float len = sqrtf(ex * ex + ey * ey);
        if (len < 0.0001f) return;
        float ax = ey / len, ay = -ex / len;
        float mx = (px[i] + px[j]) * 0.5f - cx, my = (py[i] + py[j]) * 0.5f - cy;
        if (ax * mx + ay * my < 0.0f) { ax = -ax; ay = -ay; }
        nx[i] = ax; ny[i] = ay;
    }
    int inner[3], outer[3];
    for (int i = 0; i < 3; i++) {
        int prev = (i + 2) % 3;
        float sx = nx[prev] + nx[i], sy = ny[prev] + ny[i];
        float k = 1.0f + (nx[prev] * nx[i] + ny[prev] * ny[i]);
        if (k < 0.34f) k = 0.34f;
        float mx = sx / k * 0.5f, my = sy / k * 0.5f;
        inner[i] = add_vertex(px[i] - mx, py[i] - my, r, g, b, alpha);
        outer[i] = add_vertex(px[i] + mx, py[i] + my, r, g, b, 0.0f);
    }
    add_triangle(inner[0], inner[1], inner[2]);
    for (int i = 0; i < 3; i++) add_quad(inner[i], inner[(i + 1) % 3], outer[(i + 1) % 3], outer[i]);
    if (g_depth == 0) flush();
}

static int circle_segments(float radius) {
    int n = (int)(radius * 2.2f) + 10;
    if (n < 12) n = 12;
    if (n > 56) n = 56;
    return n;
}

void vd_circle(float cx, float cy, float radius, int r, int g, int b, float alpha) {
    int n = circle_segments(radius);
    if (radius <= 0.0f || !reserve(1 + n * 2, n * 9)) return;
    float inner_radius = radius - 0.5f;
    if (inner_radius < 0.0f) inner_radius = 0.0f;
    int center = add_vertex(cx, cy, r, g, b, alpha);
    int first = g_vertex_count;
    for (int i = 0; i < n; i++) {
        float a = (float)i * 2.0f * VD_PI / (float)n;
        float c = cosf(a), s = sinf(a);
        add_vertex(cx + c * inner_radius, cy + s * inner_radius, r, g, b, alpha);
        add_vertex(cx + c * (radius + 0.5f), cy + s * (radius + 0.5f), r, g, b, 0.0f);
    }
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        int in_i = first + i * 2, out_i = in_i + 1, in_j = first + j * 2, out_j = in_j + 1;
        add_triangle(center, in_i, in_j);
        add_quad(in_i, in_j, out_j, out_i);
    }
    if (g_depth == 0) flush();
}

void vd_ring(float cx, float cy, float radius, float thickness, int r, int g, int b, float alpha) {
    int n = circle_segments(radius);
    if (radius <= 0.0f || !reserve(n * 4, n * 18)) return;
    float inner = thickness * 0.5f - 0.5f;
    float outer = thickness * 0.5f + 0.5f;
    float peak = thickness < 1.0f ? thickness : 1.0f;
    if (inner < 0.0f) inner = 0.0f;
    const float offsets[4] = { -outer, -inner, inner, outer };
    const float levels[4] = { 0.0f, peak, peak, 0.0f };
    int first = g_vertex_count;
    for (int i = 0; i < n; i++) {
        float a = (float)i * 2.0f * VD_PI / (float)n;
        float c = cosf(a), s = sinf(a);
        for (int k = 0; k < 4; k++)
            add_vertex(cx + c * (radius + offsets[k]), cy + s * (radius + offsets[k]), r, g, b, alpha * levels[k]);
    }
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        for (int k = 0; k < 3; k++) add_quad(first + i * 4 + k, first + i * 4 + k + 1, first + j * 4 + k + 1, first + j * 4 + k);
    }
    if (g_depth == 0) flush();
}

void vd_arrow(float x0, float y0, float x1, float y1, float thickness, float head_length, float head_width,
              int r, int g, int b, float alpha) {
    float dx = x1 - x0, dy = y1 - y0;
    float length = sqrtf(dx * dx + dy * dy);
    if (length < 1.0f) return;
    float ux = dx / length, uy = dy / length;
    if (head_length > length * 0.6f) head_length = length * 0.6f;
    float bx = x1 - ux * head_length, by = y1 - uy * head_length;
    float nx = -uy * head_width * 0.5f, ny = ux * head_width * 0.5f;
    vd_begin();
    vd_line(x0, y0, bx + ux * 1.0f, by + uy * 1.0f, thickness, r, g, b, alpha);
    vd_triangle(x1, y1, bx + nx, by + ny, bx - nx, by - ny, r, g, b, alpha);
    vd_end();
}
