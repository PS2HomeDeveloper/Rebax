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
#define SHAPE3D_PROP_MODEL      11
#define SHAPE3D_PROP_COLOR      12
#define SHAPE3D_PROP_WIREFRAME  13
#define SHAPE3D_PROP_VISIBLE    14
#define SHAPE3D_PROP_BASE_IMAGE 15
#define SHAPE3D_PROP_COUNT      20

static void shape3d_params(const node_property_value_t *values, float transform[9], int selected, shape_draw_params_t *params) {
    int visible = values[SHAPE3D_PROP_VISIBLE].i;
    for (int i = 0; i < 9; i++) transform[i] = values[i].f;
    params->shape = values[SHAPE3D_PROP_SHAPE].i;
    params->detail = values[SHAPE3D_PROP_DETAIL].i;
    params->model_path = values[SHAPE3D_PROP_MODEL].s;
    params->transform = transform;
    params->color = visible ? values[SHAPE3D_PROP_COLOR].i : 0x707078;
    params->wireframe = visible ? values[SHAPE3D_PROP_WIREFRAME].i : 1;
    params->selected = selected;
    params->texture_path = values[SHAPE3D_PROP_BASE_IMAGE].s;
    params->tile_x = values[SHAPE3D_PROP_BASE_IMAGE + 1].f;
    params->tile_y = values[SHAPE3D_PROP_BASE_IMAGE + 2].f;
    params->offset_x = values[SHAPE3D_PROP_BASE_IMAGE + 3].f;
    params->offset_y = values[SHAPE3D_PROP_BASE_IMAGE + 4].f;
}

void shape3d_editor_draw(const node_property_value_t *values, int property_count,
                         int cam_x, int cam_y, int cam_w, int cam_h, int selected) {
    shape_draw_camera_t camera;
    shape_draw_params_t params;
    float transform[9];
    if (property_count < SHAPE3D_PROP_COUNT) return;
    if (!values[SHAPE3D_PROP_VISIBLE].i && !selected) return;
    shape3d_params(values, transform, selected, &params);
    development_3d_get_camera(&camera, cam_x, cam_y, cam_w, cam_h);
    shape_draw_mesh(&camera, &params);
}

float shape3d_editor_hit(const node_property_value_t *values, int property_count,
                         int cam_x, int cam_y, int cam_w, int cam_h, float screen_x, float screen_y) {
    shape_draw_camera_t camera;
    shape_draw_params_t params;
    float transform[9], depth = 0.0f;
    if (property_count < SHAPE3D_PROP_COUNT) return -1.0f;
    shape3d_params(values, transform, 0, &params);
    development_3d_get_camera(&camera, cam_x, cam_y, cam_w, cam_h);
    return shape_draw_pick(&camera, &params, screen_x, screen_y, &depth) ? depth : -1.0f;
}

/* @NODE_EDITOR type=NODE_TYPE_SHAPE_3D draw_3d=shape3d_editor_draw hit_3d=shape3d_editor_hit */
