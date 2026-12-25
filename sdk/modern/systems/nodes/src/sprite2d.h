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

#ifndef REBAX_NODE_SPRITE2D_H
#define REBAX_NODE_SPRITE2D_H

#include <SDL2/SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float position_x;
    float position_y;
    float rotation;
    float scale_x;
    float scale_y;
    const char *image_path;
    int raw_width;
    int raw_height;
    int raw_format;
    int tint;
    int flip_x;
    int flip_y;
    int visible;
    SDL_Texture *texture;
    int texture_loaded;
    int load_failed;
} sprite2d_instance_t;

void sprite2d_init(void *self);
void sprite2d_update(void *self, float delta_time);
void sprite2d_draw(void *self);
void sprite2d_destroy(void *self);

#ifdef __cplusplus
}
#endif

#endif
