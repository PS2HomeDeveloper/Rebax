/*
 *  ____  _____ ____    _    __  __
 * |  _ \| ____| __ )  / \   \ \/ /
 * | |_) |  _| |  _ \ / _ \   \  / 
 * |  _ <| |___| |_) / ___ \  /  \ 
 * |_| \_\_____|____/_/   \_\/_/\_\
 *
 * Rebax Engine
 * Copyright (c) 2026 PS1HomeDeveloper
 *
 * Licensed under the MIT License.
 * See the LICENSE file for details.
 */

#ifndef REBAX_NODE_ELEMENT2D_H
#define REBAX_NODE_ELEMENT2D_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float position_x;
    float position_y;
    float rotation;
    float scale_x;
    float scale_y;
} element2d_instance_t;

void element2d_init(void *self);
void element2d_update(void *self, float delta_time);
void element2d_draw(void *self);
void element2d_destroy(void *self);

#ifdef __cplusplus
}
#endif

#endif
