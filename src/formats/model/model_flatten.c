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

static void multiply(const float *a, const float *b, float *out) {
    float result[16];
    int c, r, k;
    for (c = 0; c < 4; c++)
        for (r = 0; r < 4; r++) {
            float sum = 0.0f;
            for (k = 0; k < 4; k++) sum += a[k * 4 + r] * b[c * 4 + k];
            result[c * 4 + r] = sum;
        }
    memcpy(out, result, sizeof(result));
}

int model_flatten_world_matrices(const model_scene_t *scene, float *out) {
    int count = scene->node_count, i, pass;
    unsigned char *done = (unsigned char *)calloc((size_t)(count > 0 ? count : 1), 1);
    if (done == NULL) return 0;
    for (pass = 0; pass <= count; pass++) {
        int progress = 0;
        for (i = 0; i < count; i++) {
            const model_node_t *node = &scene->nodes[i];
            float local[16];
            if (done[i]) continue;
            if (node->parent >= 0 && node->parent < count && !done[node->parent]) continue;
            model_scene_node_matrix(node, local);
            if (node->parent >= 0 && node->parent < count) multiply(out + node->parent * 16, local, out + i * 16);
            else memcpy(out + i * 16, local, sizeof(local));
            done[i] = 1;
            progress = 1;
        }
        if (!progress) break;
    }
    for (i = 0; i < count; i++)
        if (!done[i]) {
            memset(out + i * 16, 0, sizeof(float) * 16);
            out[i * 16] = out[i * 16 + 5] = out[i * 16 + 10] = out[i * 16 + 15] = 1.0f;
        }
    free(done);
    return 1;
}

static void transform_point(const float *m, const float *p, float *out) {
    out[0] = m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12];
    out[1] = m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13];
    out[2] = m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14];
}

static void transform_direction(const float *m, const float *p, float *out) {
    float length;
    out[0] = m[0] * p[0] + m[4] * p[1] + m[8] * p[2];
    out[1] = m[1] * p[0] + m[5] * p[1] + m[9] * p[2];
    out[2] = m[2] * p[0] + m[6] * p[1] + m[10] * p[2];
    length = sqrtf(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
    if (length > 1e-12f) {
        out[0] /= length;
        out[1] /= length;
        out[2] /= length;
    }
}

static void inverse_transpose_3x3(const float *m, float *out) {
    float a = m[0], b = m[4], c = m[8], d = m[1], e = m[5], f = m[9], g = m[2], h = m[6], i = m[10];
    float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    float inv = fabsf(det) > 1e-20f ? 1.0f / det : 1.0f;
    memset(out, 0, sizeof(float) * 16);
    out[0] = (e * i - f * h) * inv;
    out[4] = -(d * i - f * g) * inv;
    out[8] = (d * h - e * g) * inv;
    out[1] = -(b * i - c * h) * inv;
    out[5] = (a * i - c * g) * inv;
    out[9] = -(a * h - b * g) * inv;
    out[2] = (b * f - c * e) * inv;
    out[6] = -(a * f - c * d) * inv;
    out[10] = (a * e - b * d) * inv;
    out[15] = 1.0f;
}

static void flatten_primitive(const model_scene_t *scene, const float *world, int node_index, const model_mesh_t *mesh, const model_primitive_t *primitive, model_flatten_fn callback, void *user) {
    const model_node_t *node = &scene->nodes[node_index];
    int count = primitive->vertex_count, v, j;
    float *positions = (float *)malloc(sizeof(float) * 3 * (size_t)(count > 0 ? count : 1));
    float *normals = primitive->normal != NULL ? (float *)malloc(sizeof(float) * 3 * (size_t)(count > 0 ? count : 1)) : NULL;
    float *joint_matrices = NULL;
    float *joint_normals = NULL;
    float normal_matrix[16];
    const model_skin_t *skin = NULL;
    if (positions == NULL || (primitive->normal != NULL && normals == NULL)) {
        free(positions);
        free(normals);
        return;
    }
    if (node->skin >= 0 && node->skin < scene->skin_count && primitive->joints != NULL && primitive->weights != NULL) skin = &scene->skins[node->skin];
    if (skin != NULL) {
        joint_matrices = (float *)malloc(sizeof(float) * 16 * (size_t)(skin->joint_count > 0 ? skin->joint_count : 1));
        joint_normals = (float *)malloc(sizeof(float) * 16 * (size_t)(skin->joint_count > 0 ? skin->joint_count : 1));
        if (joint_matrices == NULL || joint_normals == NULL) {
            free(joint_matrices);
            free(joint_normals);
            joint_matrices = joint_normals = NULL;
            skin = NULL;
        } else {
            for (j = 0; j < skin->joint_count; j++) {
                int joint_node = skin->joint_nodes[j];
                if (joint_node < 0 || joint_node >= scene->node_count) joint_node = 0;
                multiply(world + joint_node * 16, skin->inverse_bind + j * 16, joint_matrices + j * 16);
                inverse_transpose_3x3(joint_matrices + j * 16, joint_normals + j * 16);
            }
        }
    }
    inverse_transpose_3x3(world + node_index * 16, normal_matrix);
    for (v = 0; v < count; v++) {
        const float *p = primitive->position + v * 3;
        if (skin != NULL) {
            float sum[3] = { 0.0f, 0.0f, 0.0f }, nsum[3] = { 0.0f, 0.0f, 0.0f }, total = 0.0f;
            for (j = 0; j < 4; j++) {
                float weight = primitive->weights[v * 4 + j];
                int joint = primitive->joints[v * 4 + j];
                float q[3], n[3];
                if (weight <= 0.0f || joint >= skin->joint_count) continue;
                transform_point(joint_matrices + joint * 16, p, q);
                sum[0] += q[0] * weight; sum[1] += q[1] * weight; sum[2] += q[2] * weight;
                if (normals != NULL) {
                    transform_direction(joint_normals + joint * 16, primitive->normal + v * 3, n);
                    nsum[0] += n[0] * weight; nsum[1] += n[1] * weight; nsum[2] += n[2] * weight;
                }
                total += weight;
            }
            if (total <= 0.0f) transform_point(world + node_index * 16, p, positions + v * 3);
            else memcpy(positions + v * 3, sum, sizeof(sum));
            if (normals != NULL) {
                if (total <= 0.0f) transform_direction(normal_matrix, primitive->normal + v * 3, normals + v * 3);
                else memcpy(normals + v * 3, nsum, sizeof(nsum));
            }
        } else {
            transform_point(world + node_index * 16, p, positions + v * 3);
            if (normals != NULL) transform_direction(normal_matrix, primitive->normal + v * 3, normals + v * 3);
        }
    }
    if (skin != NULL && normals != NULL)
        for (v = 0; v < count; v++) {
            float length = sqrtf(normals[v * 3] * normals[v * 3] + normals[v * 3 + 1] * normals[v * 3 + 1] + normals[v * 3 + 2] * normals[v * 3 + 2]);
            if (length > 1e-12f) {
                normals[v * 3] /= length;
                normals[v * 3 + 1] /= length;
                normals[v * 3 + 2] /= length;
            }
        }
    callback(user, node_index, mesh, primitive, positions, normals);
    free(positions);
    free(normals);
    free(joint_matrices);
    free(joint_normals);
}

void model_flatten(const model_scene_t *scene, model_flatten_fn callback, void *user) {
    float *world;
    int n, p;
    if (scene->node_count == 0) return;
    world = (float *)malloc(sizeof(float) * 16 * (size_t)scene->node_count);
    if (world == NULL || !model_flatten_world_matrices(scene, world)) {
        free(world);
        return;
    }
    for (n = 0; n < scene->node_count; n++) {
        const model_node_t *node = &scene->nodes[n];
        if (node->mesh < 0 || node->mesh >= scene->mesh_count) continue;
        for (p = 0; p < scene->meshes[node->mesh].primitive_count; p++)
            flatten_primitive(scene, world, n, &scene->meshes[node->mesh], &scene->meshes[node->mesh].primitives[p], callback, user);
    }
    free(world);
}
