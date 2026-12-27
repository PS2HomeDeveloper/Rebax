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


#ifndef REBAX_NODE_CAMERA3D_H
#define REBAX_NODE_CAMERA3D_H


#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float position_x;
    float position_y;
    float position_z;
    float rotation_x;
    float rotation_y;
    float rotation_z;
    float scale_x;
    float scale_y;
    float scale_z;
    float field_of_view;
    float near_plane;
    float far_plane;
    int current;
} camera3d_instance_t;

void camera3d_init(void *self);
void camera3d_update(void *self, float delta_time);
void camera3d_draw(void *self);
void camera3d_destroy(void *self);

#ifdef __cplusplus
}
#endif

#endif
