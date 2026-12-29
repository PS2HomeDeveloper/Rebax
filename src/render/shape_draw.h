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

#ifndef SHAPE_DRAW_H
#define SHAPE_DRAW_H

typedef struct {
    float eye[3];
    float right[3];
    float up[3];
    float back[3];
    float focal;
    float center_x;
    float center_y;
    float half_w;
    float half_h;
    float near_plane;
} shape_draw_camera_t;

void shape_draw_camera_from_rotation(shape_draw_camera_t *camera, const float position[3], const float rotation[3],
                                     float fov_degrees, float near_plane, float center_x, float center_y, float view_height);

void shape_draw_world_to_screen(const shape_draw_camera_t *camera, const float world[3], float *sx, float *sy, float *depth);

typedef struct {
    int shape;
    int detail;
    const char *model_path;
    const float *transform;
    int color;
    int wireframe;
    int selected;
    const char *texture_path;
    float tile_x;
    float tile_y;
    float offset_x;
    float offset_y;
} shape_draw_params_t;

void shape_draw_mesh(const shape_draw_camera_t *camera, const shape_draw_params_t *params);

int shape_draw_pick(const shape_draw_camera_t *camera, const shape_draw_params_t *params,
                    float screen_x, float screen_y, float *depth);

#endif
