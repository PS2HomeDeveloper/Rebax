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
#include "nodes/editor/node_editor_interface.h"
#include "editor/development/3d/development_3d.h"
#include "render/shape_draw.h"

#define CAMERA3D_PROP_FOV    9
#define CAMERA3D_PROP_NEAR   10
#define CAMERA3D_PROP_COUNT  13
#define CAMERA3D_PREVIEW_DEPTH 1.6f
#define CAMERA3D_PREVIEW_ASPECT 1.7777778f
#define CAMERA3D_HIT_PIXELS 11.0f

static void camera3d_segment(const shape_draw_camera_t *view, const float a[3], const float b[3],
                             float thickness, int r, int g, int bl, float alpha) {
    float ax, ay, ad, bx, by, bd;
    shape_draw_world_to_screen(view, a, &ax, &ay, &ad);
    shape_draw_world_to_screen(view, b, &bx, &by, &bd);
    if (ad <= view->near_plane || bd <= view->near_plane) return;
    vd_line(ax, ay, bx, by, thickness, r, g, bl, alpha);
}

static int camera3d_segments(const node_property_value_t *values, int property_count, int cam_x, int cam_y, int cam_w, int cam_h,
                             shape_draw_camera_t *view, float segments[8][2][3]) {
    shape_draw_camera_t own;
    float position[3], rotation[3], corners[4][3], half_h, half_w, fov;
    if (property_count < CAMERA3D_PROP_COUNT) return 0;
    for (int i = 0; i < 3; i++) {
        position[i] = values[i].f;
        rotation[i] = values[3 + i].f;
    }
    fov = values[CAMERA3D_PROP_FOV].f;
    if (fov < 1.0f) fov = 1.0f;
    if (fov > 170.0f) fov = 170.0f;
    development_3d_get_camera(view, cam_x, cam_y, cam_w, cam_h);
    shape_draw_camera_from_rotation(&own, position, rotation, fov, values[CAMERA3D_PROP_NEAR].f, 0.0f, 0.0f, 1.0f);
    half_h = CAMERA3D_PREVIEW_DEPTH * tanf(fov * 0.5f * 0.0174532925f);
    half_w = half_h * CAMERA3D_PREVIEW_ASPECT;
    for (int c = 0; c < 4; c++) {
        float sx = (c == 0 || c == 3) ? -half_w : half_w;
        float sy = (c < 2) ? half_h : -half_h;
        for (int i = 0; i < 3; i++)
            corners[c][i] = position[i] + own.right[i] * sx + own.up[i] * sy - own.back[i] * CAMERA3D_PREVIEW_DEPTH;
    }
    for (int c = 0; c < 4; c++) {
        for (int i = 0; i < 3; i++) {
            segments[c][0][i] = position[i];
            segments[c][1][i] = corners[c][i];
            segments[4 + c][0][i] = corners[c][i];
            segments[4 + c][1][i] = corners[(c + 1) % 4][i];
        }
    }
    return 1;
}

void camera3d_editor_draw(const node_property_value_t *values, int property_count,
                          int cam_x, int cam_y, int cam_w, int cam_h, int selected) {
    shape_draw_camera_t view;
    float segments[8][2][3];
    int r = selected ? 255 : 214, g = selected ? 170 : 218, b = selected ? 40 : 224;
    if (!camera3d_segments(values, property_count, cam_x, cam_y, cam_w, cam_h, &view, segments)) return;
    vd_begin();
    for (int s = 0; s < 8; s++)
        camera3d_segment(&view, segments[s][0], segments[s][1], s < 4 ? 1.2f : 1.6f, r, g, b, s < 4 ? 0.75f : 1.0f);
    vd_end();
}

float camera3d_editor_hit(const node_property_value_t *values, int property_count,
                          int cam_x, int cam_y, int cam_w, int cam_h, float screen_x, float screen_y) {
    shape_draw_camera_t view;
    float segments[8][2][3], best = 1.0e30f;
    int hit = 0;
    if (!camera3d_segments(values, property_count, cam_x, cam_y, cam_w, cam_h, &view, segments)) return -1.0f;
    for (int s = 0; s < 8; s++) {
        float ax, ay, ad, bx, by, bd, dx, dy, len2, u, px, py;
        shape_draw_world_to_screen(&view, segments[s][0], &ax, &ay, &ad);
        shape_draw_world_to_screen(&view, segments[s][1], &bx, &by, &bd);
        if (ad <= view.near_plane || bd <= view.near_plane) continue;
        dx = bx - ax; dy = by - ay;
        len2 = dx * dx + dy * dy;
        u = len2 > 0.0001f ? ((screen_x - ax) * dx + (screen_y - ay) * dy) / len2 : 0.0f;
        u = u < 0.0f ? 0.0f : (u > 1.0f ? 1.0f : u);
        px = ax + dx * u - screen_x; py = ay + dy * u - screen_y;
        if (px * px + py * py <= CAMERA3D_HIT_PIXELS * CAMERA3D_HIT_PIXELS) {
            float depth = ad + (bd - ad) * u;
            if (depth < best) best = depth;
            hit = 1;
        }
    }
    return hit ? best : -1.0f;
}

/* @NODE_EDITOR type=NODE_TYPE_CAMERA_3D draw_3d=camera3d_editor_draw hit_3d=camera3d_editor_hit */
