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

#include "nodes/editor/node_editor_interface.h"
#include "editor/development/3d/development_3d.h"
#include "render/shape_draw.h"

#define SHAPE3D_PROP_SHAPE      9
#define SHAPE3D_PROP_DETAIL     10
#define SHAPE3D_PROP_COLOR      11
#define SHAPE3D_PROP_WIREFRAME  12
#define SHAPE3D_PROP_VISIBLE    13
#define SHAPE3D_PROP_COUNT      14

void shape3d_editor_draw(const node_property_value_t *values, int property_count,
                         int cam_x, int cam_y, int cam_w, int cam_h, int selected) {
    shape_draw_camera_t camera;
    float transform[9];
    int visible, color, wireframe;
    if (property_count < SHAPE3D_PROP_COUNT) return;
    visible = values[SHAPE3D_PROP_VISIBLE].i;
    if (!visible && !selected) return;
    for (int i = 0; i < 9; i++) transform[i] = values[i].f;
    development_3d_get_camera(&camera, cam_x, cam_y, cam_w, cam_h);
    color = visible ? values[SHAPE3D_PROP_COLOR].i : 0x707078;
    wireframe = visible ? values[SHAPE3D_PROP_WIREFRAME].i : 1;
    shape_draw_mesh(&camera, values[SHAPE3D_PROP_SHAPE].i, values[SHAPE3D_PROP_DETAIL].i, transform, color, wireframe, selected);
}

/* @NODE_EDITOR type=NODE_TYPE_SHAPE_3D draw_3d=shape3d_editor_draw */
