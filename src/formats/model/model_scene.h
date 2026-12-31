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

#ifndef MODEL_SCENE_H
#define MODEL_SCENE_H

#include <stddef.h>

#define MODEL_NAME_MAX 96
#define MODEL_PATH_MAX 512

enum { MODEL_SLOT_BASE, MODEL_SLOT_NORMAL, MODEL_SLOT_METAL_ROUGH, MODEL_SLOT_OCCLUSION, MODEL_SLOT_EMISSIVE, MODEL_SLOT_COUNT };
enum { MODEL_ALPHA_OPAQUE, MODEL_ALPHA_MASK, MODEL_ALPHA_BLEND };
enum { MODEL_PATH_TRANSLATION, MODEL_PATH_ROTATION, MODEL_PATH_SCALE };
enum { MODEL_INTERP_LINEAR, MODEL_INTERP_STEP };
enum { MODEL_LIGHT_POINT, MODEL_LIGHT_DIRECTIONAL, MODEL_LIGHT_SPOT };

typedef struct {
    char name[MODEL_NAME_MAX];
    char path[MODEL_PATH_MAX];
    unsigned char *data;
    size_t size;
} model_image_t;

typedef struct {
    int image;
    int uv_set;
    float offset[2];
    float scale[2];
    float rotation;
    int repeat_u;
    int repeat_v;
} model_texture_t;

typedef struct {
    char name[MODEL_NAME_MAX];
    float base_color[4];
    float emissive[3];
    float metallic;
    float roughness;
    float alpha_cutoff;
    int alpha_mode;
    int double_sided;
    model_texture_t slots[MODEL_SLOT_COUNT];
} model_material_t;

typedef struct {
    int material;
    int vertex_count;
    int index_count;
    float *position;
    float *normal;
    float *tangent;
    float *uv0;
    float *uv1;
    float *color;
    unsigned short *joints;
    float *weights;
    unsigned int *indices;
} model_primitive_t;

typedef struct {
    char name[MODEL_NAME_MAX];
    int primitive_count;
    model_primitive_t *primitives;
} model_mesh_t;

typedef struct {
    char name[MODEL_NAME_MAX];
    int joint_count;
    int *joint_nodes;
    float *inverse_bind;
} model_skin_t;

typedef struct {
    char name[MODEL_NAME_MAX];
    int parent;
    int mesh;
    int skin;
    int light;
    float translation[3];
    float rotation[4];
    float scale[3];
} model_node_t;

typedef struct {
    int node;
    int path;
    int interpolation;
    int key_count;
    float *times;
    float *values;
} model_channel_t;

typedef struct {
    char name[MODEL_NAME_MAX];
    float duration;
    int channel_count;
    model_channel_t *channels;
} model_animation_t;

typedef struct {
    char name[MODEL_NAME_MAX];
    int type;
    float color[3];
    float intensity;
    float range;
    float inner_angle;
    float outer_angle;
} model_light_t;

typedef struct {
    char key[48];
    char value[160];
} model_extra_t;

typedef struct {
    char source_name[MODEL_NAME_MAX];
    int image_count;
    model_image_t *images;
    int material_count;
    model_material_t *materials;
    int mesh_count;
    model_mesh_t *meshes;
    int skin_count;
    model_skin_t *skins;
    int node_count;
    model_node_t *nodes;
    int animation_count;
    model_animation_t *animations;
    int light_count;
    model_light_t *lights;
    int extra_count;
    model_extra_t *extras;
} model_scene_t;

typedef struct {
    int count;
    char lines[40][200];
} model_report_t;

model_scene_t *model_scene_create(void);
void model_scene_free(model_scene_t *scene);
void *model_scene_grow(void **array, int *count, size_t item_size);
int model_scene_add_image(model_scene_t *scene, const char *path, const char *name);
int model_scene_add_material(model_scene_t *scene, const char *name);
int model_scene_add_mesh(model_scene_t *scene, const char *name);
model_primitive_t *model_scene_add_primitive(model_mesh_t *mesh);
int model_scene_add_node(model_scene_t *scene, const char *name, int parent);
void model_scene_add_extra(model_scene_t *scene, const char *key, const char *value);
void model_primitive_free(model_primitive_t *primitive);
void model_scene_node_matrix(const model_node_t *node, float out[16]);
void model_report_add(model_report_t *report, const char *format, ...);

#endif
