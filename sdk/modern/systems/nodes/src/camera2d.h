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


#ifndef REBAX_NODE_CAMERA2D_H
#define REBAX_NODE_CAMERA2D_H


#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float position_x;
    float position_y;
    float rotation;
    float scale_x;
    float scale_y;
    float zoom;
    int current;
} camera2d_instance_t;

void camera2d_init(void *self);
void camera2d_update(void *self, float delta_time);
void camera2d_draw(void *self);
void camera2d_destroy(void *self);

#ifdef __cplusplus
}
#endif

#endif
