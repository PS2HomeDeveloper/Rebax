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

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "formats/model/model_flatten.h"
#include "formats/model/model_math.h"
#include "formats/model/rpm/rpm_internal.h"

typedef struct {
    rpm_collected_t *out;
    const model_scene_t *scene;
    int failed;
} context_t;

static int skinned_primitive(const model_scene_t *scene, int node_index, const model_primitive_t *primitive, const rpm_bones_t *bones) {
    const model_node_t *node = &scene->nodes[node_index];
    return bones->count > 0 && node->skin >= 0 && node->skin < scene->skin_count && primitive->joints != NULL && primitive->weights != NULL;
}

static int build_bones(const model_scene_t *scene, rpm_bones_t *bones) {
    unsigned char *marked = (unsigned char *)calloc((size_t)(scene->node_count > 0 ? scene->node_count : 1), 1);
    unsigned char *added = (unsigned char *)calloc((size_t)(scene->node_count > 0 ? scene->node_count : 1), 1);
    int n, s, j, progress, *order;
    memset(bones, 0, sizeof(*bones));
    bones->skin_count = 1;
    bones->node_to_bone = (int *)malloc(sizeof(int) * (size_t)(scene->node_count > 0 ? scene->node_count : 1));
    order = (int *)malloc(sizeof(int) * (size_t)(scene->node_count > 0 ? scene->node_count : 1));
    if (marked == NULL || added == NULL || bones->node_to_bone == NULL || order == NULL) {
        free(marked); free(added); free(order);
        return 0;
    }
    for (n = 0; n < scene->node_count; n++) bones->node_to_bone[n] = -1;
    for (n = 0; n < scene->node_count; n++) {
        const model_node_t *node = &scene->nodes[n];
        if (node->mesh < 0 || node->skin < 0 || node->skin >= scene->skin_count) continue;
        for (j = 0; j < scene->skins[node->skin].joint_count; j++) {
            int at = scene->skins[node->skin].joint_nodes[j], guard = 0;
            while (at >= 0 && at < scene->node_count && guard++ < scene->node_count + 1) {
                marked[at] = 1;
                at = scene->nodes[at].parent;
            }
        }
    }
    do {
        progress = 0;
        for (n = 0; n < scene->node_count; n++) {
            int parent = scene->nodes[n].parent;
            if (!marked[n] || added[n]) continue;
            if (parent >= 0 && parent < scene->node_count && !added[parent]) continue;
            added[n] = 1;
            order[bones->count++] = n;
            progress = 1;
        }
    } while (progress);
    free(marked);
    free(added);
    if (bones->count > 0) {
        float *world = (float *)malloc(sizeof(float) * 16 * (size_t)scene->node_count);
        bones->node = order;
        bones->parent = (int *)malloc(sizeof(int) * (size_t)bones->count);
        bones->inverse_bind = (float *)malloc(sizeof(float) * 16 * (size_t)bones->count);
        if (bones->parent == NULL || bones->inverse_bind == NULL || world == NULL || !model_flatten_world_matrices(scene, world)) {
            free(world);
            return 0;
        }
        for (j = 0; j < bones->count; j++) bones->node_to_bone[bones->node[j]] = j;
        for (j = 0; j < bones->count; j++) {
            int parent = scene->nodes[bones->node[j]].parent;
            bones->parent[j] = parent >= 0 && parent < scene->node_count ? bones->node_to_bone[parent] : -1;
            if (!model_math_invert(world + bones->node[j] * 16, bones->inverse_bind + j * 16)) {
                memset(bones->inverse_bind + j * 16, 0, sizeof(float) * 16);
                bones->inverse_bind[j * 16] = bones->inverse_bind[j * 16 + 5] = bones->inverse_bind[j * 16 + 10] = bones->inverse_bind[j * 16 + 15] = 1.0f;
            }
        }
        {
            unsigned char *taken = (unsigned char *)calloc((size_t)bones->count, 1);
            int first_skin = -1;
            if (taken == NULL) { free(world); return 0; }
            for (n = 0; n < scene->node_count; n++) {
                const model_node_t *node = &scene->nodes[n];
                if (node->mesh < 0 || node->skin < 0 || node->skin >= scene->skin_count) continue;
                if (first_skin < 0) first_skin = node->skin;
                else if (node->skin != first_skin) bones->skin_count = 2;
                s = node->skin;
                for (j = 0; j < scene->skins[s].joint_count; j++) {
                    int bone = bones->node_to_bone[scene->skins[s].joint_nodes[j]];
                    if (bone < 0 || taken[bone]) continue;
                    memcpy(bones->inverse_bind + bone * 16, scene->skins[s].inverse_bind + j * 16, sizeof(float) * 16);
                    taken[bone] = 1;
                }
            }
            free(taken);
        }
        free(world);
    } else {
        free(order);
    }
    return 1;
}

static rpm_soup_t *soup_for(rpm_collected_t *out, int material, int skinned) {
    int i;
    for (i = 0; i < out->soup_count; i++)
        if (out->soups[i].material == material && out->soups[i].skinned == skinned) return &out->soups[i];
    if (out->soup_count == out->soup_capacity) {
        int capacity = out->soup_capacity > 0 ? out->soup_capacity * 2 : 8;
        rpm_soup_t *grown = (rpm_soup_t *)realloc(out->soups, sizeof(rpm_soup_t) * (size_t)capacity);
        if (grown == NULL) return NULL;
        out->soups = grown;
        out->soup_capacity = capacity;
    }
    memset(&out->soups[out->soup_count], 0, sizeof(rpm_soup_t));
    out->soups[out->soup_count].material = material;
    out->soups[out->soup_count].skinned = skinned;
    return &out->soups[out->soup_count++];
}

static int resize(void **array, size_t bytes) {
    void *grown = realloc(*array, bytes > 0 ? bytes : 1);
    if (grown == NULL) return 0;
    *array = grown;
    return 1;
}

static void synth_normals(const float *position, const unsigned int *index, int vertex_count, int index_count, float *normal) {
    int t, v;
    memset(normal, 0, sizeof(float) * 3 * (size_t)vertex_count);
    for (t = 0; t + 2 < index_count; t += 3) {
        const float *a = position + index[t] * 3, *b = position + index[t + 1] * 3, *c = position + index[t + 2] * 3;
        float u[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, w[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        float n[3] = { u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0] };
        int k;
        for (k = 0; k < 3; k++) {
            float *dst = normal + index[t + k] * 3;
            dst[0] += n[0]; dst[1] += n[1]; dst[2] += n[2];
        }
    }
    for (v = 0; v < vertex_count; v++) {
        float *n = normal + v * 3, length = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (length > 1e-12f) { n[0] /= length; n[1] /= length; n[2] /= length; }
        else { n[0] = 0.0f; n[1] = 1.0f; n[2] = 0.0f; }
    }
}

static void pick_influences(const model_primitive_t *primitive, int vertex, const int *joint_to_bone, int joint_count, unsigned char *bone, float *weight) {
    int pair_joint[4], k, m;
    float pair_weight[4], total = 0.0f;
    int count = 0;
    for (k = 0; k < 4; k++) {
        int joint = primitive->joints[vertex * 4 + k];
        float w = primitive->weights[vertex * 4 + k];
        int b = joint < joint_count ? joint_to_bone[joint] : -1;
        if (w <= 0.0f || b < 0) continue;
        pair_joint[count] = b;
        pair_weight[count] = w;
        count++;
    }
    for (k = 0; k < count; k++)
        for (m = k + 1; m < count; m++)
            if (pair_weight[m] > pair_weight[k]) {
                float w = pair_weight[k]; int j = pair_joint[k];
                pair_weight[k] = pair_weight[m]; pair_joint[k] = pair_joint[m];
                pair_weight[m] = w; pair_joint[m] = j;
            }
    for (k = 0; k < count; k++) total += pair_weight[k];
    for (k = 0; k < 4; k++) {
        bone[k] = k < count ? (unsigned char)pair_joint[k] : (count > 0 ? (unsigned char)pair_joint[0] : 0);
        weight[k] = k < count && total > 0.0f ? pair_weight[k] / total : 0.0f;
    }
    if (count == 0) weight[0] = 1.0f;
}

static void on_primitive(void *user, int node_index, const model_mesh_t *mesh, const model_primitive_t *primitive, const float *positions, const float *normals) {
    context_t *context = (context_t *)user;
    rpm_collected_t *out = context->out;
    const model_scene_t *scene = context->scene;
    int skinned = skinned_primitive(scene, node_index, primitive, &out->bones), material = primitive->material;
    rpm_soup_t *soup;
    int base, v, i, count = primitive->vertex_count;
    const int *joint_to_bone = NULL;
    int *joint_map = NULL;
    (void)mesh;
    if (context->failed || count <= 0 || primitive->index_count < 3 || primitive->position == NULL || primitive->indices == NULL) return;
    soup = soup_for(out, material, skinned);
    if (soup == NULL) { context->failed = 1; return; }
    base = soup->vertex_count;
    if (!resize((void **)&soup->position, sizeof(float) * 3 * (size_t)(base + count)) || !resize((void **)&soup->normal, sizeof(float) * 3 * (size_t)(base + count)) ||
        !resize((void **)&soup->uv, sizeof(float) * 2 * (size_t)(base + count)) || !resize((void **)&soup->color, sizeof(float) * 4 * (size_t)(base + count)) ||
        !resize((void **)&soup->index, sizeof(unsigned int) * (size_t)(soup->index_count + primitive->index_count)) ||
        (skinned && (!resize((void **)&soup->bone, 4 * (size_t)(base + count)) || !resize((void **)&soup->weight, sizeof(float) * 4 * (size_t)(base + count))))) {
        context->failed = 1;
        return;
    }
    if (skinned) {
        const model_skin_t *skin = &scene->skins[scene->nodes[node_index].skin];
        joint_map = (int *)malloc(sizeof(int) * (size_t)(skin->joint_count > 0 ? skin->joint_count : 1));
        if (joint_map == NULL) { context->failed = 1; return; }
        for (i = 0; i < skin->joint_count; i++) joint_map[i] = skin->joint_nodes[i] >= 0 && skin->joint_nodes[i] < scene->node_count ? out->bones.node_to_bone[skin->joint_nodes[i]] : -1;
        joint_to_bone = joint_map;
        for (v = 0; v < count; v++) pick_influences(primitive, v, joint_to_bone, skin->joint_count, soup->bone + (base + v) * 4, soup->weight + (base + v) * 4);
    }
    memcpy(soup->position + base * 3, skinned ? primitive->position : positions, sizeof(float) * 3 * (size_t)count);
    if (primitive->normal != NULL) {
        memcpy(soup->normal + base * 3, skinned ? primitive->normal : normals, sizeof(float) * 3 * (size_t)count);
    } else {
        synth_normals(skinned ? primitive->position : positions, primitive->indices, count, primitive->index_count, soup->normal + base * 3);
        out->synthetic_normals = 1;
    }
    for (v = 0; v < count; v++) {
        float *uv = soup->uv + (base + v) * 2, *color = soup->color + (base + v) * 4;
        uv[0] = primitive->uv0 != NULL ? primitive->uv0[v * 2] : 0.0f;
        uv[1] = primitive->uv0 != NULL ? primitive->uv0[v * 2 + 1] : 0.0f;
        if (uv[0] < -0.001f || uv[0] > 1.001f || uv[1] < -0.001f || uv[1] > 1.001f) out->uv_out_of_range = 1;
        if (primitive->color != NULL) memcpy(color, primitive->color + v * 4, sizeof(float) * 4);
        else color[0] = color[1] = color[2] = color[3] = 1.0f;
    }
    for (i = 0; i < primitive->index_count; i++) soup->index[soup->index_count + i] = primitive->indices[i] + (unsigned)base;
    soup->vertex_count += count;
    soup->index_count += primitive->index_count - primitive->index_count % 3;
    if (primitive->tangent != NULL) out->tangent_dropped = 1;
    if (primitive->uv1 != NULL) out->second_uv_dropped = 1;
    free(joint_map);
}

int rpm_collect(const model_scene_t *scene, rpm_collected_t *out) {
    context_t context;
    memset(out, 0, sizeof(*out));
    if (!build_bones(scene, &out->bones)) return 0;
    out->skins_merged = out->bones.skin_count > 1;
    context.out = out;
    context.scene = scene;
    context.failed = 0;
    model_flatten(scene, on_primitive, &context);
    return !context.failed;
}

void rpm_collected_free(rpm_collected_t *collected) {
    int i;
    for (i = 0; i < collected->soup_count; i++) {
        rpm_soup_t *soup = &collected->soups[i];
        free(soup->position); free(soup->normal); free(soup->uv); free(soup->color);
        free(soup->bone); free(soup->weight); free(soup->index);
    }
    free(collected->soups);
    free(collected->bones.node);
    free(collected->bones.parent);
    free(collected->bones.node_to_bone);
    free(collected->bones.inverse_bind);
    memset(collected, 0, sizeof(*collected));
}
