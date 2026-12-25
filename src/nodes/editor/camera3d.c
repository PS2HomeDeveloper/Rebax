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

static void camera3d_segment(const shape_draw_camera_t *view, const float a[3], const float b[3],
                             float thickness, int r, int g, int bl, float alpha) {
    float ax, ay, ad, bx, by, bd;
    shape_draw_world_to_screen(view, a, &ax, &ay, &ad);
    shape_draw_world_to_screen(view, b, &bx, &by, &bd);
    if (ad <= view->near_plane || bd <= view->near_plane) return;
    vd_line(ax, ay, bx, by, thickness, r, g, bl, alpha);
}

void camera3d_editor_draw(const node_property_value_t *values, int property_count,
                          int cam_x, int cam_y, int cam_w, int cam_h, int selected) {
    shape_draw_camera_t view, own;
    float position[3], rotation[3], corners[4][3], top[3][3], half_h, half_w;
    float fov;
    int r = selected ? 255 : 214, g = selected ? 170 : 218, b = selected ? 40 : 224;
    if (property_count < CAMERA3D_PROP_COUNT) return;
    for (int i = 0; i < 3; i++) {
        position[i] = values[i].f;
        rotation[i] = values[3 + i].f;
    }
    fov = values[CAMERA3D_PROP_FOV].f;
    if (fov < 1.0f) fov = 1.0f;
    if (fov > 170.0f) fov = 170.0f;
    development_3d_get_camera(&view, cam_x, cam_y, cam_w, cam_h);
    shape_draw_camera_from_rotation(&own, position, rotation, fov, values[CAMERA3D_PROP_NEAR].f, 0.0f, 0.0f, 1.0f);
    half_h = CAMERA3D_PREVIEW_DEPTH * tanf(fov * 0.5f * 0.0174532925f);
    half_w = half_h * CAMERA3D_PREVIEW_ASPECT;
    for (int c = 0; c < 4; c++) {
        float sx = (c == 0 || c == 3) ? -half_w : half_w;
        float sy = (c < 2) ? half_h : -half_h;
        for (int i = 0; i < 3; i++)
            corners[c][i] = position[i] + own.right[i] * sx + own.up[i] * sy - own.back[i] * CAMERA3D_PREVIEW_DEPTH;
    }
    for (int i = 0; i < 3; i++) {
        float lift = half_h * 1.45f;
        top[0][i] = position[i] + own.right[i] * (-half_w * 0.35f) + own.up[i] * (half_h * 1.1f) - own.back[i] * CAMERA3D_PREVIEW_DEPTH;
        top[1][i] = position[i] + own.up[i] * lift - own.back[i] * CAMERA3D_PREVIEW_DEPTH;
        top[2][i] = position[i] + own.right[i] * (half_w * 0.35f) + own.up[i] * (half_h * 1.1f) - own.back[i] * CAMERA3D_PREVIEW_DEPTH;
    }
    vd_begin();
    for (int c = 0; c < 4; c++) {
        camera3d_segment(&view, position, corners[c], 1.2f, r, g, b, 0.75f);
        camera3d_segment(&view, corners[c], corners[(c + 1) % 4], 1.6f, r, g, b, 1.0f);
    }
    camera3d_segment(&view, top[0], top[1], 1.6f, r, g, b, 1.0f);
    camera3d_segment(&view, top[1], top[2], 1.6f, r, g, b, 1.0f);
    camera3d_segment(&view, top[2], top[0], 1.6f, r, g, b, 1.0f);
    vd_end();
}

/* @NODE_EDITOR type=NODE_TYPE_CAMERA_3D draw_3d=camera3d_editor_draw */
