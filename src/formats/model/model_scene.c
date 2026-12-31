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

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "formats/model/model_scene.h"

void *model_scene_grow(void **array, int *count, size_t item_size) {
    void *grown = realloc(*array, item_size * (size_t)(*count + 1));
    char *slot;
    if (grown == NULL) return NULL;
    *array = grown;
    slot = (char *)grown + item_size * (size_t)(*count);
    memset(slot, 0, item_size);
    (*count)++;
    return slot;
}

static void copy_name(char *target, size_t size, const char *source) {
    snprintf(target, size, "%s", source != NULL ? source : "");
}

model_scene_t *model_scene_create(void) {
    return (model_scene_t *)calloc(1, sizeof(model_scene_t));
}

void model_primitive_free(model_primitive_t *primitive) {
    free(primitive->position);
    free(primitive->normal);
    free(primitive->tangent);
    free(primitive->uv0);
    free(primitive->uv1);
    free(primitive->color);
    free(primitive->joints);
    free(primitive->weights);
    free(primitive->indices);
}

void model_scene_free(model_scene_t *scene) {
    int i, k;
    if (scene == NULL) return;
    for (i = 0; i < scene->image_count; i++) free(scene->images[i].data);
    for (i = 0; i < scene->mesh_count; i++) {
        for (k = 0; k < scene->meshes[i].primitive_count; k++) model_primitive_free(&scene->meshes[i].primitives[k]);
        free(scene->meshes[i].primitives);
    }
    for (i = 0; i < scene->skin_count; i++) {
        free(scene->skins[i].joint_nodes);
        free(scene->skins[i].inverse_bind);
    }
    for (i = 0; i < scene->animation_count; i++) {
        for (k = 0; k < scene->animations[i].channel_count; k++) {
            free(scene->animations[i].channels[k].times);
            free(scene->animations[i].channels[k].values);
        }
        free(scene->animations[i].channels);
    }
    free(scene->images);
    free(scene->materials);
    free(scene->meshes);
    free(scene->skins);
    free(scene->nodes);
    free(scene->animations);
    free(scene->lights);
    free(scene->extras);
    free(scene);
}

int model_scene_add_image(model_scene_t *scene, const char *path, const char *name) {
    model_image_t *image = (model_image_t *)model_scene_grow((void **)&scene->images, &scene->image_count, sizeof(model_image_t));
    if (image == NULL) return -1;
    copy_name(image->path, sizeof(image->path), path);
    copy_name(image->name, sizeof(image->name), name);
    return scene->image_count - 1;
}

int model_scene_add_material(model_scene_t *scene, const char *name) {
    model_material_t *material = (model_material_t *)model_scene_grow((void **)&scene->materials, &scene->material_count, sizeof(model_material_t));
    int s;
    if (material == NULL) return -1;
    copy_name(material->name, sizeof(material->name), name);
    material->base_color[0] = material->base_color[1] = material->base_color[2] = material->base_color[3] = 1.0f;
    material->roughness = 1.0f;
    material->alpha_cutoff = 0.5f;
    for (s = 0; s < MODEL_SLOT_COUNT; s++) {
        material->slots[s].image = -1;
        material->slots[s].scale[0] = material->slots[s].scale[1] = 1.0f;
        material->slots[s].repeat_u = material->slots[s].repeat_v = 1;
    }
    return scene->material_count - 1;
}

int model_scene_add_mesh(model_scene_t *scene, const char *name) {
    model_mesh_t *mesh = (model_mesh_t *)model_scene_grow((void **)&scene->meshes, &scene->mesh_count, sizeof(model_mesh_t));
    if (mesh == NULL) return -1;
    copy_name(mesh->name, sizeof(mesh->name), name);
    return scene->mesh_count - 1;
}

model_primitive_t *model_scene_add_primitive(model_mesh_t *mesh) {
    model_primitive_t *primitive = (model_primitive_t *)model_scene_grow((void **)&mesh->primitives, &mesh->primitive_count, sizeof(model_primitive_t));
    if (primitive != NULL) primitive->material = -1;
    return primitive;
}

int model_scene_add_node(model_scene_t *scene, const char *name, int parent) {
    model_node_t *node = (model_node_t *)model_scene_grow((void **)&scene->nodes, &scene->node_count, sizeof(model_node_t));
    if (node == NULL) return -1;
    copy_name(node->name, sizeof(node->name), name);
    node->parent = parent;
    node->mesh = node->skin = node->light = -1;
    node->rotation[3] = 1.0f;
    node->scale[0] = node->scale[1] = node->scale[2] = 1.0f;
    return scene->node_count - 1;
}

void model_scene_add_extra(model_scene_t *scene, const char *key, const char *value) {
    model_extra_t *extra = (model_extra_t *)model_scene_grow((void **)&scene->extras, &scene->extra_count, sizeof(model_extra_t));
    if (extra == NULL) return;
    copy_name(extra->key, sizeof(extra->key), key);
    copy_name(extra->value, sizeof(extra->value), value);
}

void model_scene_node_matrix(const model_node_t *node, float out[16]) {
    float x = node->rotation[0], y = node->rotation[1], z = node->rotation[2], w = node->rotation[3];
    out[0] = (1.0f - 2.0f * (y * y + z * z)) * node->scale[0];
    out[1] = (2.0f * (x * y + z * w)) * node->scale[0];
    out[2] = (2.0f * (x * z - y * w)) * node->scale[0];
    out[3] = 0.0f;
    out[4] = (2.0f * (x * y - z * w)) * node->scale[1];
    out[5] = (1.0f - 2.0f * (x * x + z * z)) * node->scale[1];
    out[6] = (2.0f * (y * z + x * w)) * node->scale[1];
    out[7] = 0.0f;
    out[8] = (2.0f * (x * z + y * w)) * node->scale[2];
    out[9] = (2.0f * (y * z - x * w)) * node->scale[2];
    out[10] = (1.0f - 2.0f * (x * x + y * y)) * node->scale[2];
    out[11] = 0.0f;
    out[12] = node->translation[0];
    out[13] = node->translation[1];
    out[14] = node->translation[2];
    out[15] = 1.0f;
}

void model_report_add(model_report_t *report, const char *format, ...) {
    va_list args;
    if (report == NULL || report->count >= 40) return;
    va_start(args, format);
    vsnprintf(report->lines[report->count], sizeof(report->lines[0]), format, args);
    va_end(args);
    report->count++;
}
