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

#include "editor/ui/vector_draw.h"
#include "nodes/editor/node_editor_interface.h"
#include "editor/development/2d/development_2d.h"

#define CAMERA2D_PROP_COUNT 7

void camera2d_editor_draw(const node_property_value_t *values, int property_count,
                          int cam_x, int cam_y, int cam_w, int cam_h, int selected) {
    int sx, sy;
    float fx, fy;
    int r = selected ? 255 : 232, g = selected ? 170 : 182, b = selected ? 40 : 74;
    if (property_count < CAMERA2D_PROP_COUNT) return;
    development_2d_project(values[0].f, values[1].f, cam_x, cam_y, cam_w, cam_h, &sx, &sy);
    fx = (float)sx;
    fy = (float)sy;
    vd_begin();
    vd_line(fx - 11.0f, fy - 7.0f, fx + 11.0f, fy - 7.0f, 2.0f, r, g, b, 1.0f);
    vd_line(fx + 11.0f, fy - 7.0f, fx + 11.0f, fy + 7.0f, 2.0f, r, g, b, 1.0f);
    vd_line(fx + 11.0f, fy + 7.0f, fx - 11.0f, fy + 7.0f, 2.0f, r, g, b, 1.0f);
    vd_line(fx - 11.0f, fy + 7.0f, fx - 11.0f, fy - 7.0f, 2.0f, r, g, b, 1.0f);
    vd_ring(fx, fy, 3.5f, 2.0f, r, g, b, 1.0f);
    vd_end();
}

/* @NODE_EDITOR type=NODE_TYPE_CAMERA_2D draw_2d=camera2d_editor_draw */
