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


#ifndef REBAX_NODE_SHAPE3D_H
#define REBAX_NODE_SHAPE3D_H

#include <SDL2/SDL.h>

typedef struct {
    float depth;
    float shade;
    int index;
} shape3d_sort_t;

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
    int shape;
    int detail;
    int color;
    int wireframe;
    int visible;
    const char *base_color_map;
    const char *normal_map;
    const char *roughness_map;
    const char *metallic_map;
    const char *occlusion_map;
    const char *emission_map;
    float tiling_x;
    float tiling_y;

    float *vertices;
    unsigned short *triangles;
    unsigned short *edges;
    int vertex_count;
    int triangle_count;
    int edge_count;
    int built_shape;
    int built_detail;
    float *view;
    float *screen;
    shape3d_sort_t *order;
    SDL_Vertex *geometry;
} shape3d_instance_t;

void shape3d_init(void *self);
void shape3d_update(void *self, float delta_time);
void shape3d_draw(void *self);
void shape3d_destroy(void *self);

#ifdef __cplusplus
}
#endif

#endif
