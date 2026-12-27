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
    int tint;
    float opacity;
    int flip_x;
    int flip_y;
    float size_width;
    float size_height;
    int region_enabled;
    int region_x;
    int region_y;
    int region_width;
    int region_height;
    int frames_horizontal;
    int frames_vertical;
    int frames_current;
    int offset_centered;
    float offset_x;
    float offset_y;
    int visible;
    int raw_width;
    int raw_height;
    int raw_format;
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
