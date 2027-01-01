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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "formats/model/rpm/rpm_internal.h"

static float *alloc_floats(int count) {
    return (float *)calloc((size_t)count > 0 ? (size_t)count : 1, sizeof(float));
}

static int skin_stride(int encoding) {
    static const int stride[4] = { 0, 1, 4, 8 };
    return encoding >= 0 && encoding < 4 ? stride[encoding] : 0;
}

static void read_positions(const unsigned char *src, int encoding, int count, const float scale[3], const float offset[3], float *out) {
    int v, k;
    for (v = 0; v < count; v++) {
        if (encoding == RPM_POS_F32) {
            for (k = 0; k < 3; k++) out[v * 3 + k] = rpm_rd_f32(src + v * 16 + k * 4);
        } else {
            for (k = 0; k < 3; k++) out[v * 3 + k] = (float)rpm_rd_i16(src + v * 8 + k * 2) * scale[k] + offset[k];
        }
    }
}

static void read_normals(const unsigned char *src, int encoding, int count, float *out) {
    int v, k;
    for (v = 0; v < count; v++) {
        float length;
        for (k = 0; k < 3; k++)
            out[v * 3 + k] = encoding == RPM_NRM_F32 ? rpm_rd_f32(src + v * 16 + k * 4) : (float)(signed char)src[v * 4 + k] / 127.0f;
        length = out[v * 3] * out[v * 3] + out[v * 3 + 1] * out[v * 3 + 1] + out[v * 3 + 2] * out[v * 3 + 2];
        if (length > 1e-12f) {
            float inverse = 1.0f / sqrtf(length);
            for (k = 0; k < 3; k++) out[v * 3 + k] *= inverse;
        } else {
            out[v * 3 + 1] = 1.0f;
        }
    }
}

static void read_uvs(const unsigned char *src, int encoding, int count, float *out) {
    int v;
    for (v = 0; v < count * 2; v++) {
        if (encoding == RPM_UV_F32) out[v] = rpm_rd_f32(src + v * 4);
        else if (encoding == RPM_UV_I16) out[v] = (float)rpm_rd_i16(src + v * 2) / 256.0f;
        else out[v] = (float)src[v] / 255.0f;
    }
}

static void read_skin(const unsigned char *src, int encoding, int count, int bone_count, unsigned short *joints, float *weights) {
    int v, k, stride = skin_stride(encoding);
    for (v = 0; v < count; v++) {
        const unsigned char *p = src + v * stride;
        int used = encoding == RPM_SKIN_1 ? 1 : (encoding == RPM_SKIN_2 ? 2 : 4);
        for (k = 0; k < 4; k++) {
            unsigned bone = k < used ? p[k] : 0;
            joints[v * 4 + k] = (unsigned short)(bone < (unsigned)bone_count ? bone : 0);
            weights[v * 4 + k] = 0.0f;
        }
        if (encoding == RPM_SKIN_1) weights[v * 4] = 1.0f;
        else for (k = 0; k < used; k++) weights[v * 4 + k] = (float)p[used + k] / 255.0f;
    }
}

static int read_chunk(const rpm_view_t *section, const unsigned char *record, model_mesh_t *mesh, int bone_count, int material_count, const float scale[3], const float offset[3]) {
    int pos_enc = (int)(section->info & 15u), nrm_enc = (int)((section->info >> 4) & 15u), uv_enc = (int)((section->info >> 8) & 15u);
    int col_enc = (int)((section->info >> 12) & 15u), skin_enc = (int)((section->info >> 16) & 15u);
    unsigned material = rpm_rd_u32(record);
    size_t vertices = rpm_rd_u32(record + 8), indices = rpm_rd_u32(record + 12);
    size_t pos_off = rpm_rd_u32(record + 16), nrm_off = rpm_rd_u32(record + 20), uv_off = rpm_rd_u32(record + 24);
    size_t col_off = rpm_rd_u32(record + 28), skin_off = rpm_rd_u32(record + 32), idx_off = rpm_rd_u32(record + 36);
    int skinned = rpm_rd_u32(record + 40) != 0 && bone_count > 0 && skin_off != 0 && skin_stride(skin_enc) > 0;
    const unsigned char *base = section->data;
    model_primitive_t *primitive;
    size_t k;
    if (vertices == 0 || vertices > RPM_MAX_SUBMESH_VERTICES || indices == 0 || indices % 3 != 0) return 0;
    if ((pos_enc != RPM_POS_F32 && pos_enc != RPM_POS_I16)) return 0;
    if (!rpm_range_ok(section->size, pos_off, vertices, pos_enc == RPM_POS_F32 ? 16 : 8)) return 0;
    if (!rpm_range_ok(section->size, idx_off, indices, 2)) return 0;
    if (nrm_enc == RPM_NRM_NONE) nrm_off = 0;
    if (nrm_off != 0 && !rpm_range_ok(section->size, nrm_off, vertices, nrm_enc == RPM_NRM_F32 ? 16 : 4)) return 0;
    if (uv_enc == RPM_UV_NONE) uv_off = 0;
    if (uv_off != 0 && !rpm_range_ok(section->size, uv_off, vertices, uv_enc == RPM_UV_F32 ? 8 : (uv_enc == RPM_UV_I16 ? 4 : 2))) return 0;
    if (col_off != 0 && (col_enc != RPM_COL_U8 || !rpm_range_ok(section->size, col_off, vertices, 4))) return 0;
    if (skinned && !rpm_range_ok(section->size, skin_off, vertices, (size_t)skin_stride(skin_enc))) return 0;
    for (k = 0; k < indices; k++) if (rpm_rd_u16(base + idx_off + k * 2) >= vertices) return 0;
    primitive = model_scene_add_primitive(mesh);
    if (primitive == NULL) return 0;
    primitive->material = material != 0xFFFFFFFFu && material < (unsigned)material_count ? (int)material : -1;
    primitive->vertex_count = (int)vertices;
    primitive->index_count = (int)indices;
    primitive->position = alloc_floats((int)vertices * 3);
    primitive->indices = (unsigned int *)calloc(indices, sizeof(unsigned int));
    if (primitive->position == NULL || primitive->indices == NULL) return 0;
    read_positions(base + pos_off, pos_enc, (int)vertices, scale, offset, primitive->position);
    for (k = 0; k < indices; k++) primitive->indices[k] = rpm_rd_u16(base + idx_off + k * 2);
    if (nrm_off != 0) {
        primitive->normal = alloc_floats((int)vertices * 3);
        if (primitive->normal == NULL) return 0;
        read_normals(base + nrm_off, nrm_enc, (int)vertices, primitive->normal);
    }
    if (uv_off != 0) {
        primitive->uv0 = alloc_floats((int)vertices * 2);
        if (primitive->uv0 == NULL) return 0;
        read_uvs(base + uv_off, uv_enc, (int)vertices, primitive->uv0);
    }
    if (col_off != 0) {
        primitive->color = alloc_floats((int)vertices * 4);
        if (primitive->color == NULL) return 0;
        for (k = 0; k < vertices * 4; k++) primitive->color[k] = (float)base[col_off + k] / 255.0f;
    }
    if (skinned) {
        primitive->joints = (unsigned short *)calloc(vertices * 4, sizeof(unsigned short));
        primitive->weights = alloc_floats((int)vertices * 4);
        if (primitive->joints == NULL || primitive->weights == NULL) return 0;
        read_skin(base + skin_off, skin_enc, (int)vertices, bone_count, primitive->joints, primitive->weights);
    }
    return 1;
}

int rpm_read_meshes(const rpm_file_t *file, model_scene_t *scene, int skin, int bone_count, model_report_t *report) {
    const rpm_view_t *section = rpm_file_section(file, RPM_SECTION_MESH);
    size_t chunks, i;
    float scale[3], offset[3];
    int static_mesh = -1, skinned_mesh = -1, skipped = 0, k;
    char name[MODEL_NAME_MAX];
    if (section == NULL) return 1;
    if (section->size < RPM_MESH_HEADER_SIZE) return 0;
    chunks = rpm_rd_u32(section->data);
    if (!rpm_range_ok(section->size, RPM_MESH_HEADER_SIZE, chunks, RPM_SUBMESH_SIZE)) return 0;
    for (k = 0; k < 3; k++) {
        scale[k] = rpm_rd_f32(section->data + 16 + k * 4);
        offset[k] = rpm_rd_f32(section->data + 32 + k * 4);
    }
    for (i = 0; i < chunks; i++) {
        const unsigned char *record = section->data + RPM_MESH_HEADER_SIZE + i * RPM_SUBMESH_SIZE;
        int skinned = rpm_rd_u32(record + 40) != 0 && bone_count > 0 && skin >= 0;
        int *target = skinned ? &skinned_mesh : &static_mesh;
        if (*target < 0) {
            int node;
            snprintf(name, sizeof(name), "%s", scene->source_name[0] != '\0' ? scene->source_name : "Model");
            *target = model_scene_add_mesh(scene, name);
            node = model_scene_add_node(scene, name, -1);
            if (*target < 0 || node < 0) return 0;
            scene->nodes[node].mesh = *target;
            if (skinned) scene->nodes[node].skin = skin;
        }
        if (!read_chunk(section, record, &scene->meshes[*target], bone_count, scene->material_count, scale, offset)) skipped++;
    }
    if (skipped > 0 && report != NULL) model_report_add(report, "%d damaged parts of the model were skipped", skipped);
    return 1;
}
