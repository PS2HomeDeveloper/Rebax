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

#ifndef REBAX_NODE_ELEMENT3D_H
#define REBAX_NODE_ELEMENT3D_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float position_x, position_y, position_z;
    float rotation_x, rotation_y, rotation_z;
    float scale_x, scale_y, scale_z;
} element3d_instance_t;

void element3d_init(void *self);
void element3d_update(void *self, float delta_time);
void element3d_draw(void *self);
void element3d_destroy(void *self);

#ifdef __cplusplus
}
#endif

#endif
