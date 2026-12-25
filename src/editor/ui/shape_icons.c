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

#include "editor/ui/shape_icons.h"
#include "editor/ui/vector_draw.h"

#define ICON_LIGHT_R 226
#define ICON_LIGHT_G 230
#define ICON_LIGHT_B 238
#define ICON_MID_R 168
#define ICON_MID_G 176
#define ICON_MID_B 192
#define ICON_DARK_R 112
#define ICON_DARK_G 120
#define ICON_DARK_B 138
#define ICON_PI 3.14159265f

static void quad(float cx, float cy, float s, const float p[8], int r, int g, int b, float alpha) {
    vd_triangle_flat(cx + p[0] * s, cy + p[1] * s, cx + p[2] * s, cy + p[3] * s, cx + p[4] * s, cy + p[5] * s, r, g, b, alpha);
    vd_triangle_flat(cx + p[0] * s, cy + p[1] * s, cx + p[4] * s, cy + p[5] * s, cx + p[6] * s, cy + p[7] * s, r, g, b, alpha);
}

static void tri(float cx, float cy, float s, float ax, float ay, float bx, float by, float px, float py, int r, int g, int b, float alpha) {
    vd_triangle_flat(cx + ax * s, cy + ay * s, cx + bx * s, cy + by * s, cx + px * s, cy + py * s, r, g, b, alpha);
}

static void ellipse_fill(float cx, float cy, float rx, float ry, int r, int g, int b, float alpha) {
    const int n = 20;
    for (int i = 0; i < n; i++) {
        float a0 = (float)i * 2.0f * ICON_PI / (float)n, a1 = (float)(i + 1) * 2.0f * ICON_PI / (float)n;
        vd_triangle_flat(cx, cy, cx + cosf(a0) * rx, cy + sinf(a0) * ry, cx + cosf(a1) * rx, cy + sinf(a1) * ry, r, g, b, alpha);
    }
}

static void ellipse_ring(float cx, float cy, float outer_rx, float outer_ry, float inner_rx, float inner_ry, int r, int g, int b, float alpha) {
    const int n = 28;
    for (int i = 0; i < n; i++) {
        float a0 = (float)i * 2.0f * ICON_PI / (float)n, a1 = (float)(i + 1) * 2.0f * ICON_PI / (float)n;
        float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        vd_triangle_flat(cx + c0 * outer_rx, cy + s0 * outer_ry, cx + c1 * outer_rx, cy + s1 * outer_ry, cx + c1 * inner_rx, cy + s1 * inner_ry, r, g, b, alpha);
        vd_triangle_flat(cx + c0 * outer_rx, cy + s0 * outer_ry, cx + c1 * inner_rx, cy + s1 * inner_ry, cx + c0 * inner_rx, cy + s0 * inner_ry, r, g, b, alpha);
    }
}

void shape_icons_draw(int icon, float cx, float cy, float size, float alpha) {
    float s = size * 0.5f;
    vd_begin();
    switch (icon) {
        case 0: {
            const float top[8] = { -0.87f, -0.5f, 0.0f, -1.0f, 0.87f, -0.5f, 0.0f, 0.0f };
            const float left[8] = { -0.87f, -0.5f, 0.0f, 0.0f, 0.0f, 1.0f, -0.87f, 0.5f };
            const float right[8] = { 0.0f, 0.0f, 0.87f, -0.5f, 0.87f, 0.5f, 0.0f, 1.0f };
            quad(cx, cy, s, top, ICON_LIGHT_R, ICON_LIGHT_G, ICON_LIGHT_B, alpha);
            quad(cx, cy, s, left, ICON_MID_R, ICON_MID_G, ICON_MID_B, alpha);
            quad(cx, cy, s, right, ICON_DARK_R, ICON_DARK_G, ICON_DARK_B, alpha);
            break;
        }
        case 1:
            vd_circle(cx, cy, s * 0.95f, ICON_DARK_R, ICON_DARK_G, ICON_DARK_B, alpha);
            vd_circle(cx - s * 0.12f, cy - s * 0.12f, s * 0.78f, ICON_MID_R, ICON_MID_G, ICON_MID_B, alpha);
            vd_circle(cx - s * 0.3f, cy - s * 0.32f, s * 0.38f, ICON_LIGHT_R, ICON_LIGHT_G, ICON_LIGHT_B, alpha * 0.9f);
            break;
        case 2: {
            const float body[8] = { -0.6f, -0.6f, 0.6f, -0.6f, 0.6f, 0.62f, -0.6f, 0.62f };
            quad(cx, cy, s, body, ICON_MID_R, ICON_MID_G, ICON_MID_B, alpha);
            ellipse_fill(cx, cy + s * 0.62f, s * 0.6f, s * 0.26f, ICON_MID_R, ICON_MID_G, ICON_MID_B, alpha);
            ellipse_fill(cx, cy - s * 0.6f, s * 0.6f, s * 0.26f, ICON_LIGHT_R, ICON_LIGHT_G, ICON_LIGHT_B, alpha);
            break;
        }
        case 3:
            ellipse_fill(cx, cy + s * 0.62f, s * 0.7f, s * 0.26f, ICON_DARK_R, ICON_DARK_G, ICON_DARK_B, alpha);
            tri(cx, cy, s, 0.0f, -1.0f, -0.7f, 0.62f, 0.0f, 0.62f, ICON_LIGHT_R, ICON_LIGHT_G, ICON_LIGHT_B, alpha);
            tri(cx, cy, s, 0.0f, -1.0f, 0.0f, 0.62f, 0.7f, 0.62f, ICON_MID_R, ICON_MID_G, ICON_MID_B, alpha);
            ellipse_fill(cx, cy + s * 0.62f, s * 0.7f, s * 0.2f, ICON_MID_R, ICON_MID_G, ICON_MID_B, alpha);
            break;
        case 4:
            tri(cx, cy, s, 0.0f, -1.0f, -0.9f, 0.45f, 0.05f, 0.9f, ICON_LIGHT_R, ICON_LIGHT_G, ICON_LIGHT_B, alpha);
            tri(cx, cy, s, 0.0f, -1.0f, 0.05f, 0.9f, 0.9f, 0.35f, ICON_MID_R, ICON_MID_G, ICON_MID_B, alpha);
            break;
        case 5: {
            const float face[8] = { -0.95f, 0.5f, -0.45f, -0.45f, 0.95f, -0.45f, 0.45f, 0.5f };
            quad(cx, cy, s, face, ICON_MID_R, ICON_MID_G, ICON_MID_B, alpha);
            vd_line(cx - s * 0.7f, cy + s * 0.02f, cx + s * 0.7f, cy + s * 0.02f, 1.0f, ICON_LIGHT_R, ICON_LIGHT_G, ICON_LIGHT_B, alpha * 0.6f);
            break;
        }
        case 6:
            ellipse_ring(cx, cy + s * 0.06f, s * 0.95f, s * 0.62f, s * 0.42f, s * 0.2f, ICON_DARK_R, ICON_DARK_G, ICON_DARK_B, alpha);
            ellipse_ring(cx, cy - s * 0.04f, s * 0.95f, s * 0.62f, s * 0.42f, s * 0.2f, ICON_MID_R, ICON_MID_G, ICON_MID_B, alpha);
            ellipse_ring(cx, cy - s * 0.04f, s * 0.8f, s * 0.5f, s * 0.54f, s * 0.3f, ICON_LIGHT_R, ICON_LIGHT_G, ICON_LIGHT_B, alpha * 0.55f);
            break;
        default:
            vd_arrow(cx, cy - s * 0.85f, cx, cy + s * 0.2f, 2.4f, s * 0.6f, s * 0.7f, ICON_LIGHT_R, ICON_LIGHT_G, ICON_LIGHT_B, alpha);
            vd_line(cx - s * 0.8f, cy + s * 0.1f, cx - s * 0.8f, cy + s * 0.8f, 2.2f, ICON_MID_R, ICON_MID_G, ICON_MID_B, alpha);
            vd_line(cx - s * 0.8f, cy + s * 0.8f, cx + s * 0.8f, cy + s * 0.8f, 2.2f, ICON_MID_R, ICON_MID_G, ICON_MID_B, alpha);
            vd_line(cx + s * 0.8f, cy + s * 0.8f, cx + s * 0.8f, cy + s * 0.1f, 2.2f, ICON_MID_R, ICON_MID_G, ICON_MID_B, alpha);
            break;
    }
    vd_end();
}
