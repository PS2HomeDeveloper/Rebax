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
#include "rebax_shape3d.h"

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
    const void *model;
    int color;
    int wireframe;
    int visible;
    const char *base_color_image;
    float base_color_tile_x;
    float base_color_tile_y;
    float base_color_offset_x;
    float base_color_offset_y;
    const char *normal_image;
    float normal_tile_x;
    float normal_tile_y;
    float normal_offset_x;
    float normal_offset_y;
    const char *roughness_image;
    float roughness_tile_x;
    float roughness_tile_y;
    float roughness_offset_x;
    float roughness_offset_y;
    const char *metallic_image;
    float metallic_tile_x;
    float metallic_tile_y;
    float metallic_offset_x;
    float metallic_offset_y;
    const char *occlusion_image;
    float occlusion_tile_x;
    float occlusion_tile_y;
    float occlusion_offset_x;
    float occlusion_offset_y;
    const char *emission_image;
    float emission_tile_x;
    float emission_tile_y;
    float emission_offset_x;
    float emission_offset_y;

    float *vertices;
    unsigned short *triangles;
    unsigned short *edges;
    int vertex_count;
    int triangle_count;
    int edge_count;
    int built_shape;
    int built_detail;
    float *uvs;
    SDL_Texture *base_texture;
    int texture_state;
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
