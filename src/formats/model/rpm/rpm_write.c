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

#include "filesystem/rebax_fs.h"
#include "formats/model/model_flatten.h"
#include "formats/model/model_math.h"
#include "formats/model/rpm/rpm_internal.h"
#include "libraries/bytes/byte_buffer.h"

typedef struct {
    byte_buf_t data;
} string_table_t;

typedef struct {
    unsigned id;
    unsigned info;
    byte_buf_t data;
} section_t;

typedef struct {
    const rpm_soup_t *soup;
    int vertex_count;
    int index_count;
    int *source;
    unsigned short *index;
} chunk_t;

typedef struct {
    int over_influenced;
    int fixed_overflow;
    int uv_clamped;
} stats_t;

static void put_f32(byte_buf_t *b, float v) {
    uint32_t u;
    memcpy(&u, &v, 4);
    byte_buf_u32(b, u);
}

static void put_i16(byte_buf_t *b, int v) {
    byte_buf_u16(b, (uint32_t)(uint16_t)(int16_t)v);
}

static int round_clamp(float v, int lo, int hi) {
    int r = (int)floorf(v + 0.5f);
    return r < lo ? lo : (r > hi ? hi : r);
}

static void align_to(byte_buf_t *b, size_t alignment) {
    while (b->size % alignment) byte_buf_u8(b, 0);
}

static unsigned string_add(string_table_t *table, const char *text) {
    size_t at = 1;
    size_t length;
    if (text == NULL || text[0] == '\0') return 0;
    length = strlen(text);
    while (at < table->data.size) {
        const char *existing = (const char *)table->data.data + at;
        size_t existing_length = strlen(existing);
        if (existing_length == length && memcmp(existing, text, length) == 0) return (unsigned)at;
        at += existing_length + 1;
    }
    at = table->data.size;
    byte_buf_put(&table->data, text, length + 1);
    return (unsigned)at;
}

static void build_chunks(const rpm_soup_t *soup, chunk_t **chunks, int *count, int *capacity) {
    int *remap = (int *)malloc(sizeof(int) * (size_t)soup->vertex_count);
    int t, k, current_vertices = 0, current_indices = 0;
    chunk_t *chunk = NULL;
    if (remap == NULL) return;
    for (t = 0; t < soup->vertex_count; t++) remap[t] = -1;
    for (t = 0; t + 2 < soup->index_count; t += 3) {
        int fresh = 0;
        for (k = 0; k < 3; k++) {
            unsigned vertex = soup->index[t + k];
            if (vertex < (unsigned)soup->vertex_count && remap[vertex] < 0) {
                int same = 0, m;
                for (m = 0; m < k; m++) if (soup->index[t + m] == vertex) same = 1;
                if (!same) fresh++;
            }
        }
        if (chunk == NULL || current_vertices + fresh > RPM_MAX_SUBMESH_VERTICES) {
            if (chunk != NULL)
                for (k = 0; k < current_vertices; k++) remap[chunk->source[k]] = -1;
            if (*count == *capacity) {
                int grown_capacity = *capacity > 0 ? *capacity * 2 : 8;
                chunk_t *grown = (chunk_t *)realloc(*chunks, sizeof(chunk_t) * (size_t)grown_capacity);
                if (grown == NULL) { free(remap); return; }
                *chunks = grown;
                *capacity = grown_capacity;
            }
            chunk = &(*chunks)[(*count)++];
            memset(chunk, 0, sizeof(*chunk));
            chunk->soup = soup;
            chunk->source = (int *)malloc(sizeof(int) * (size_t)soup->vertex_count);
            chunk->index = (unsigned short *)malloc(sizeof(unsigned short) * (size_t)soup->index_count);
            if (chunk->source == NULL || chunk->index == NULL) { free(remap); return; }
            current_vertices = current_indices = 0;
        }
        for (k = 0; k < 3; k++) {
            unsigned vertex = soup->index[t + k];
            if (vertex >= (unsigned)soup->vertex_count) vertex = 0;
            if (remap[vertex] < 0) {
                remap[vertex] = current_vertices;
                chunk->source[current_vertices++] = (int)vertex;
            }
            chunk->index[current_indices++] = (unsigned short)remap[vertex];
        }
        chunk->vertex_count = current_vertices;
        chunk->index_count = current_indices;
    }
    free(remap);
}

static void free_chunks(chunk_t *chunks, int count) {
    int i;
    for (i = 0; i < count; i++) {
        free(chunks[i].source);
        free(chunks[i].index);
    }
    free(chunks);
}

static int has_real_colors(const rpm_collected_t *c) {
    int s, v, k;
    for (s = 0; s < c->soup_count; s++)
        for (v = 0; v < c->soups[s].vertex_count; v++)
            for (k = 0; k < 4; k++)
                if (fabsf(c->soups[s].color[v * 4 + k] - 1.0f) > 0.002f) return 1;
    return 0;
}

static void write_skin_weights(byte_buf_t *b, const rpm_soup_t *soup, int vertex, int influences, stats_t *stats) {
    const unsigned char *bone = soup->bone + vertex * 4;
    const float *weight = soup->weight + vertex * 4;
    float total = 0.0f;
    int k, w[4] = { 0, 0, 0, 0 }, sum = 0;
    int used = influences == 4 ? 4 : influences;
    for (k = 0; k < 4; k++) if (weight[k] > 0.0f) total += k < used ? weight[k] : 0.0f;
    for (k = used; k < 4; k++) if (weight[k] > 0.001f) { stats->over_influenced = 1; break; }
    if (influences == 1) {
        byte_buf_u8(b, bone[0]);
        return;
    }
    for (k = 0; k < used; k++) {
        w[k] = total > 0.0f ? round_clamp(weight[k] / total * 255.0f, 0, 255) : (k == 0 ? 255 : 0);
        sum += w[k];
    }
    w[0] += 255 - sum;
    if (w[0] < 0) w[0] = 0;
    for (k = 0; k < used; k++) byte_buf_u8(b, bone[k]);
    for (k = 0; k < used; k++) byte_buf_u8(b, (uint32_t)w[k]);
}

static void compute_bounds(const rpm_collected_t *c, float offset[3], float *scale) {
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, extent = 0.0f;
    int s, v, k;
    for (s = 0; s < c->soup_count; s++)
        for (v = 0; v < c->soups[s].vertex_count; v++)
            for (k = 0; k < 3; k++) {
                float p = c->soups[s].position[v * 3 + k];
                if (p < lo[k]) lo[k] = p;
                if (p > hi[k]) hi[k] = p;
            }
    for (k = 0; k < 3; k++) {
        if (lo[k] > hi[k]) lo[k] = hi[k] = 0.0f;
        offset[k] = (lo[k] + hi[k]) * 0.5f;
        if (hi[k] - lo[k] > extent) extent = hi[k] - lo[k];
    }
    *scale = extent > 1e-9f ? extent * 0.5f / 32767.0f : 1.0f / 32767.0f;
}

static int build_mesh(section_t *section, const rpm_collected_t *c, const rpm_settings_t *s, string_table_t *strings, int baked, float offset[3], float *scale, stats_t *stats, const model_scene_t *scene) {
    chunk_t *chunks = NULL;
    int chunk_count = 0, chunk_capacity = 0, i, vertex_total = 0, index_total = 0, k, v;
    int write_normals = s->nrm_enc != RPM_NRM_NONE, write_colors = baked || (s->keep_colors && has_real_colors(c));
    int skin_enc = s->influences == 1 ? RPM_SKIN_1 : (s->influences == 2 ? RPM_SKIN_2 : RPM_SKIN_4);
    byte_buf_t *b = &section->data;
    size_t table_at;
    float mesh_scale = 1.0f;
    float mesh_offset[3] = { 0.0f, 0.0f, 0.0f };
    for (i = 0; i < c->soup_count; i++) build_chunks(&c->soups[i], &chunks, &chunk_count, &chunk_capacity);
    for (i = 0; i < chunk_count; i++) { vertex_total += chunks[i].vertex_count; index_total += chunks[i].index_count; }
    if (s->pos_enc == RPM_POS_I16) {
        compute_bounds(c, mesh_offset, &mesh_scale);
    }
    *scale = mesh_scale;
    memcpy(offset, mesh_offset, sizeof(mesh_offset));
    byte_buf_u32(b, (uint32_t)chunk_count);
    byte_buf_u32(b, (uint32_t)vertex_total);
    byte_buf_u32(b, (uint32_t)index_total);
    byte_buf_u32(b, 0);
    for (k = 0; k < 3; k++) put_f32(b, mesh_scale);
    put_f32(b, 0.0f);
    for (k = 0; k < 3; k++) put_f32(b, mesh_offset[k]);
    put_f32(b, 0.0f);
    table_at = b->size;
    byte_buf_zero(b, (size_t)chunk_count * RPM_SUBMESH_SIZE);
    for (i = 0; i < chunk_count; i++) {
        const chunk_t *chunk = &chunks[i];
        const rpm_soup_t *soup = chunk->soup;
        size_t record = table_at + (size_t)i * RPM_SUBMESH_SIZE;
        unsigned pos_off, nrm_off = 0, uv_off = 0, col_off = 0, skin_off = 0, idx_off;
        const char *material_name = soup->material >= 0 && soup->material < scene->material_count ? scene->materials[soup->material].name : "";
        align_to(b, 16);
        pos_off = (unsigned)b->size;
        for (v = 0; v < chunk->vertex_count; v++) {
            const float *p = soup->position + chunk->source[v] * 3;
            if (s->pos_enc == RPM_POS_F32) {
                put_f32(b, p[0]); put_f32(b, p[1]); put_f32(b, p[2]); put_f32(b, 1.0f);
            } else {
                for (k = 0; k < 3; k++) put_i16(b, round_clamp((p[k] - mesh_offset[k]) / mesh_scale, -32767, 32767));
                put_i16(b, 0);
            }
        }
        if (write_normals) {
            align_to(b, 16);
            nrm_off = (unsigned)b->size;
            for (v = 0; v < chunk->vertex_count; v++) {
                const float *n = soup->normal + chunk->source[v] * 3;
                if (s->nrm_enc == RPM_NRM_F32) {
                    put_f32(b, n[0]); put_f32(b, n[1]); put_f32(b, n[2]); put_f32(b, 0.0f);
                } else {
                    for (k = 0; k < 3; k++) byte_buf_u8(b, (uint32_t)(uint8_t)(int8_t)round_clamp(n[k] * 127.0f, -127, 127));
                    byte_buf_u8(b, 0);
                }
            }
        }
        if (s->uv_enc != RPM_UV_NONE) {
            align_to(b, 16);
            uv_off = (unsigned)b->size;
            for (v = 0; v < chunk->vertex_count; v++) {
                const float *uv = soup->uv + chunk->source[v] * 2;
                for (k = 0; k < 2; k++) {
                    if (s->uv_enc == RPM_UV_F32) put_f32(b, uv[k]);
                    else if (s->uv_enc == RPM_UV_I16) put_i16(b, round_clamp(uv[k] * 256.0f, -32767, 32767));
                    else {
                        if (uv[k] < -0.001f || uv[k] > 1.001f) stats->uv_clamped = 1;
                        byte_buf_u8(b, (uint32_t)round_clamp(uv[k] * 255.0f, 0, 255));
                    }
                }
            }
        }
        if (write_colors) {
            align_to(b, 16);
            col_off = (unsigned)b->size;
            for (v = 0; v < chunk->vertex_count; v++)
                for (k = 0; k < 4; k++) byte_buf_u8(b, (uint32_t)round_clamp(soup->color[chunk->source[v] * 4 + k] * 255.0f, 0, 255));
        }
        if (soup->skinned) {
            align_to(b, 16);
            skin_off = (unsigned)b->size;
            for (v = 0; v < chunk->vertex_count; v++) write_skin_weights(b, soup, chunk->source[v], s->influences, stats);
        }
        align_to(b, 16);
        idx_off = (unsigned)b->size;
        for (v = 0; v < chunk->index_count; v++) byte_buf_u16(b, chunk->index[v]);
        byte_buf_set_u32(b, record, soup->material >= 0 ? (uint32_t)soup->material : 0xFFFFFFFFu);
        byte_buf_set_u32(b, record + 4, string_add(strings, material_name));
        byte_buf_set_u32(b, record + 8, (uint32_t)chunk->vertex_count);
        byte_buf_set_u32(b, record + 12, (uint32_t)chunk->index_count);
        byte_buf_set_u32(b, record + 16, pos_off);
        byte_buf_set_u32(b, record + 20, nrm_off);
        byte_buf_set_u32(b, record + 24, uv_off);
        byte_buf_set_u32(b, record + 28, col_off);
        byte_buf_set_u32(b, record + 32, skin_off);
        byte_buf_set_u32(b, record + 36, idx_off);
        byte_buf_set_u32(b, record + 40, soup->skinned ? 1u : 0u);
    }
    section->id = RPM_SECTION_MESH;
    section->info = (unsigned)s->pos_enc | ((unsigned)(write_normals ? s->nrm_enc : RPM_NRM_NONE) << 4) | ((unsigned)s->uv_enc << 8) |
                    ((unsigned)(write_colors ? RPM_COL_U8 : RPM_COL_NONE) << 12) | ((unsigned)skin_enc << 16);
    free_chunks(chunks, chunk_count);
    return !b->failed;
}

static void put_rotation_fixed(byte_buf_t *b, const float rot[9], stats_t *stats) {
    int i;
    for (i = 0; i < 9; i++) {
        int raw = (int)floorf(rot[i] * 4096.0f + 0.5f);
        if (raw > 32767 || raw < -32767) { stats->fixed_overflow = 1; raw = raw > 0 ? 32767 : -32767; }
        put_i16(b, raw);
    }
    put_i16(b, 0);
}

static void put_translation_fixed(byte_buf_t *b, const float t[3], float unit) {
    int k;
    for (k = 0; k < 3; k++) byte_buf_u32(b, (uint32_t)(int32_t)floorf(t[k] / unit + 0.5f));
}

static int build_skeleton(section_t *section, const rpm_collected_t *c, const rpm_settings_t *s, string_table_t *strings, float unit, const model_scene_t *scene, stats_t *stats) {
    const rpm_bones_t *bones = &c->bones;
    byte_buf_t *b = &section->data;
    int i, k;
    byte_buf_u32(b, (uint32_t)bones->count);
    byte_buf_u32(b, (uint32_t)s->pose_enc);
    put_f32(b, unit);
    byte_buf_u32(b, 0);
    for (i = 0; i < bones->count; i++) {
        const model_node_t *node = &scene->nodes[bones->node[i]];
        const float *ibm = bones->inverse_bind + i * 16;
        byte_buf_u32(b, (uint32_t)(int32_t)bones->parent[i]);
        byte_buf_u32(b, string_add(strings, node->name));
        if (s->pose_enc == RPM_POSE_F32) {
            for (k = 0; k < 3; k++) put_f32(b, node->translation[k]);
            for (k = 0; k < 4; k++) put_f32(b, node->rotation[k]);
            for (k = 0; k < 3; k++) put_f32(b, node->scale[k]);
            for (k = 0; k < 12; k++) put_f32(b, ibm[(k % 4) * 4 + k / 4]);
        } else {
            float rot[9], m3[9];
            int r, col;
            model_math_quat_to_matrix(node->rotation, rot);
            for (r = 0; r < 3; r++) for (col = 0; col < 3; col++) m3[r * 3 + col] = rot[r * 3 + col] * node->scale[col];
            put_rotation_fixed(b, m3, stats);
            put_translation_fixed(b, node->translation, unit);
            for (r = 0; r < 3; r++) for (col = 0; col < 3; col++) m3[r * 3 + col] = ibm[col * 4 + r];
            put_rotation_fixed(b, m3, stats);
            put_translation_fixed(b, ibm + 12, unit);
        }
    }
    section->id = RPM_SECTION_SKELETON;
    section->info = (unsigned)s->pose_enc;
    return !b->failed;
}

static int build_animation(section_t *section, const rpm_clip_t *clips, int clip_count, int bone_count, const rpm_settings_t *s, string_table_t *strings) {
    byte_buf_t *b = &section->data;
    int written = 0, i, f, k, bn;
    size_t table_at;
    for (i = 0; i < clip_count; i++) if (clips[i].pose != NULL) written++;
    byte_buf_u32(b, (uint32_t)written);
    byte_buf_u32(b, (uint32_t)s->anim_enc);
    byte_buf_u32(b, 0);
    byte_buf_u32(b, 0);
    table_at = b->size;
    byte_buf_zero(b, (size_t)written * RPM_CLIP_SIZE);
    written = 0;
    for (i = 0; i < clip_count; i++) {
        const rpm_clip_t *clip = &clips[i];
        size_t record;
        float range = 1e-6f;
        int has_scale = 0, frame_size;
        unsigned data_off;
        if (clip->pose == NULL) continue;
        for (f = 0; f < clip->frame_count * bone_count; f++) {
            const float *pose = clip->pose + (size_t)f * RPM_POSE_FLOATS;
            for (k = 0; k < 3; k++) {
                if (fabsf(pose[k]) > range) range = fabsf(pose[k]);
                if (fabsf(pose[7 + k] - 1.0f) > 0.002f) has_scale = 1;
            }
        }
        frame_size = s->anim_enc == RPM_ANIM_F32 ? 40 : (s->anim_enc == RPM_ANIM_QUANT ? (has_scale ? 20 : 14) : 24);
        align_to(b, 4);
        data_off = (unsigned)b->size;
        for (f = 0; f < clip->frame_count; f++)
            for (bn = 0; bn < bone_count; bn++) {
                const float *pose = clip->pose + ((size_t)f * (size_t)bone_count + (size_t)bn) * RPM_POSE_FLOATS;
                if (s->anim_enc == RPM_ANIM_F32) {
                    for (k = 0; k < 10; k++) put_f32(b, pose[k]);
                } else if (s->anim_enc == RPM_ANIM_QUANT) {
                    for (k = 0; k < 3; k++) put_i16(b, round_clamp(pose[k] / range * 32767.0f, -32767, 32767));
                    for (k = 0; k < 4; k++) put_i16(b, round_clamp(pose[3 + k] * 32767.0f, -32767, 32767));
                    if (has_scale) for (k = 0; k < 3; k++) put_i16(b, round_clamp(pose[7 + k] * 4096.0f, -32767, 32767));
                } else {
                    float rot[9];
                    int r, col;
                    model_math_quat_to_matrix(pose + 3, rot);
                    for (r = 0; r < 3; r++) for (col = 0; col < 3; col++) put_i16(b, round_clamp(rot[r * 3 + col] * pose[7 + col] * 4096.0f, -32767, 32767));
                    for (k = 0; k < 3; k++) put_i16(b, round_clamp(pose[k] / range * 32767.0f, -32767, 32767));
                }
            }
        record = table_at + (size_t)written * RPM_CLIP_SIZE;
        byte_buf_set_u32(b, record, string_add(strings, clip->name));
        {
            uint32_t bits;
            memcpy(&bits, &clip->fps, 4);
            byte_buf_set_u32(b, record + 4, bits);
            memcpy(&bits, &range, 4);
            byte_buf_set_u32(b, record + 24, bits);
            memcpy(&bits, &clip->duration, 4);
            byte_buf_set_u32(b, record + 32, bits);
        }
        byte_buf_set_u32(b, record + 8, (uint32_t)clip->frame_count);
        byte_buf_set_u32(b, record + 12, (uint32_t)bone_count);
        byte_buf_set_u32(b, record + 16, data_off);
        byte_buf_set_u32(b, record + 20, has_scale ? 1u : 0u);
        byte_buf_set_u32(b, record + 28, (uint32_t)frame_size);
        written++;
    }
    section->id = RPM_SECTION_ANIMATION;
    section->info = (unsigned)s->anim_enc;
    return !b->failed;
}

static void put_color_u8(byte_buf_t *b, const float *c, int count, float alpha) {
    int k;
    for (k = 0; k < 4; k++) byte_buf_u8(b, (uint32_t)round_clamp((k < count ? c[k] : alpha) * 255.0f, 0, 255));
}

static int build_materials(section_t *section, const model_scene_t *scene, const rpm_settings_t *s, string_table_t *strings) {
    byte_buf_t *b = &section->data;
    int i, slot, k;
    byte_buf_u32(b, (uint32_t)scene->material_count);
    byte_buf_u32(b, 0);
    byte_buf_u32(b, 0);
    byte_buf_u32(b, 0);
    for (i = 0; i < scene->material_count; i++) {
        const model_material_t *m = &scene->materials[i];
        float emissive[3] = { 0, 0, 0 }, metallic = 0.0f, roughness = 1.0f;
        size_t start = b->size;
        if (s->keep_all_slots) {
            memcpy(emissive, m->emissive, sizeof(emissive));
            metallic = m->metallic;
            roughness = m->roughness;
        }
        byte_buf_u32(b, string_add(strings, m->name));
        byte_buf_u32(b, (uint32_t)m->alpha_mode | (m->double_sided ? 16u : 0u));
        put_f32(b, m->alpha_cutoff);
        byte_buf_u32(b, 0);
        for (k = 0; k < 4; k++) put_f32(b, m->base_color[k]);
        for (k = 0; k < 3; k++) put_f32(b, emissive[k]);
        put_f32(b, metallic);
        put_f32(b, roughness);
        byte_buf_zero(b, 12);
        put_color_u8(b, m->base_color, 4, 1.0f);
        put_color_u8(b, emissive, 3, 1.0f);
        byte_buf_zero(b, 8);
        for (slot = 0; slot < MODEL_SLOT_COUNT; slot++) {
            const model_texture_t *t = &m->slots[slot];
            const model_image_t *image = t->image >= 0 && t->image < scene->image_count ? &scene->images[t->image] : NULL;
            int keep = image != NULL && (s->keep_all_slots || slot == MODEL_SLOT_BASE);
            byte_buf_u32(b, keep ? string_add(strings, image->path[0] != '\0' ? image->path : image->name) : 0);
            byte_buf_u32(b, (uint32_t)t->uv_set);
            put_f32(b, t->offset[0]); put_f32(b, t->offset[1]);
            put_f32(b, t->scale[0]); put_f32(b, t->scale[1]);
            put_f32(b, t->rotation);
            byte_buf_u32(b, (t->repeat_u ? 1u : 0u) | (t->repeat_v ? 2u : 0u));
        }
        if (b->size - start != RPM_MATERIAL_SIZE) return 0;
    }
    section->id = RPM_SECTION_MATERIALS;
    return !b->failed;
}

static int build_lights(section_t *section, const model_scene_t *scene, string_table_t *strings) {
    byte_buf_t *b = &section->data;
    float *world = (float *)malloc(sizeof(float) * 16 * (size_t)(scene->node_count > 0 ? scene->node_count : 1));
    int n, count = 0, k;
    size_t count_at;
    if (world == NULL) return 0;
    if (!model_flatten_world_matrices(scene, world)) { free(world); return 0; }
    count_at = b->size;
    byte_buf_zero(b, 16);
    for (n = 0; n < scene->node_count; n++) {
        const model_node_t *node = &scene->nodes[n];
        const model_light_t *l;
        float direction[3], length, color[4];
        int fixed[3];
        size_t start = b->size;
        if (node->light < 0 || node->light >= scene->light_count) continue;
        l = &scene->lights[node->light];
        direction[0] = -world[n * 16 + 8]; direction[1] = -world[n * 16 + 9]; direction[2] = -world[n * 16 + 10];
        length = sqrtf(direction[0] * direction[0] + direction[1] * direction[1] + direction[2] * direction[2]);
        if (length > 1e-12f) for (k = 0; k < 3; k++) direction[k] /= length;
        byte_buf_u32(b, string_add(strings, node->name));
        byte_buf_u32(b, (uint32_t)l->type);
        for (k = 0; k < 3; k++) put_f32(b, l->color[k]);
        put_f32(b, l->intensity);
        put_f32(b, l->range);
        put_f32(b, l->inner_angle);
        put_f32(b, l->outer_angle);
        byte_buf_u32(b, 0);
        for (k = 0; k < 3; k++) put_f32(b, world[n * 16 + 12 + k]);
        put_f32(b, 0.0f);
        for (k = 0; k < 3; k++) put_f32(b, direction[k]);
        put_f32(b, 0.0f);
        memcpy(color, l->color, sizeof(float) * 3);
        put_color_u8(b, color, 3, 1.0f);
        for (k = 0; k < 3; k++) fixed[k] = round_clamp(direction[k] * 4096.0f, -32767, 32767);
        for (k = 0; k < 3; k++) put_i16(b, fixed[k]);
        put_i16(b, 0);
        byte_buf_zero(b, RPM_LIGHT_SIZE - (b->size - start));
        count++;
    }
    free(world);
    byte_buf_set_u32(b, count_at, (uint32_t)count);
    section->id = RPM_SECTION_LIGHTS;
    return !b->failed && count > 0;
}

static void free_sections(section_t *sections, int count) {
    int i;
    for (i = 0; i < count; i++) byte_buf_free(&sections[i].data);
}

static int assemble(const char *path, unsigned magic, unsigned flags, section_t *sections, int count) {
    byte_buf_t file;
    size_t offset, i;
    int ok;
    byte_buf_init(&file);
    offset = (16 + (size_t)count * 16 + 15) & ~(size_t)15;
    byte_buf_u32(&file, magic);
    byte_buf_u16(&file, RPM_VERSION);
    byte_buf_u16(&file, (uint32_t)count);
    byte_buf_u32(&file, 0);
    byte_buf_u32(&file, flags);
    for (i = 0; i < (size_t)count; i++) {
        byte_buf_u32(&file, sections[i].id);
        byte_buf_u32(&file, (uint32_t)offset);
        byte_buf_u32(&file, (uint32_t)sections[i].data.size);
        byte_buf_u32(&file, sections[i].info);
        offset = (offset + sections[i].data.size + 15) & ~(size_t)15;
    }
    for (i = 0; i < (size_t)count; i++) {
        align_to(&file, 16);
        byte_buf_put(&file, sections[i].data.data, sections[i].data.size);
    }
    align_to(&file, 16);
    byte_buf_set_u32(&file, 8, (uint32_t)file.size);
    ok = !file.failed && rebax_fs_write_atomic(path, file.data, file.size);
    byte_buf_free(&file);
    return ok;
}

int rpm_write(const model_scene_t *scene, const char *path, const rpm_choice_t *choice, model_report_t *report) {
    rpm_settings_t s;
    rpm_collected_t collected;
    rpm_clip_t *clips = NULL;
    section_t sections[6];
    string_table_t strings;
    stats_t stats;
    int section_count = 0, clip_count = 0, ignored = 0, baked = 0, lights_kept = 0, i, ok = 0;
    float offset[3], unit = 1.0f;
    rpm_info_t info;
    memset(&stats, 0, sizeof(stats));
    memset(sections, 0, sizeof(sections));
    memset(&strings, 0, sizeof(strings));
    rpm_settings_from_choice(choice, &s);
    rpm_inspect(scene, &info);
    if (!rpm_collect(scene, &collected)) {
        model_report_add(report, "The model is too large to convert");
        rpm_collected_free(&collected);
        return 0;
    }
    if (collected.bones.count > RPM_MAX_BONES) {
        model_report_add(report, "The model has %d bones, and the limit is %d", collected.bones.count, RPM_MAX_BONES);
        rpm_collected_free(&collected);
        return 0;
    }
    byte_buf_init(&strings.data);
    byte_buf_u8(&strings.data, 0);
    for (i = 0; i < 6; i++) byte_buf_init(&sections[i].data);
    if (s.bake_lights && info.has_lights) baked = rpm_bake_lights(scene, &collected);
    if (collected.soup_count > 0) {
        if (!build_mesh(&sections[section_count], &collected, &s, &strings, baked, offset, &unit, &stats, scene)) goto done;
        section_count++;
    }
    if (collected.bones.count > 0) {
        if (!build_skeleton(&sections[section_count], &collected, &s, &strings, unit, scene, &stats)) goto done;
        section_count++;
        if (!rpm_sample_clips(scene, &collected.bones, s.anim_fps, &clips, &clip_count, &ignored)) goto done;
        if (clip_count > 0) {
            int usable = 0;
            for (i = 0; i < clip_count; i++) if (clips[i].pose != NULL) usable++;
            if (usable > 0) {
                if (!build_animation(&sections[section_count], clips, clip_count, collected.bones.count, &s, &strings)) goto done;
                section_count++;
            }
        }
    }
    if (scene->material_count > 0) {
        if (!build_materials(&sections[section_count], scene, &s, &strings)) goto done;
        section_count++;
    }
    if (info.has_lights && !baked) {
        if (build_lights(&sections[section_count], scene, &strings)) { section_count++; lights_kept = 1; }
    }
    sections[section_count].id = RPM_SECTION_STRINGS;
    sections[section_count].data = strings.data;
    memset(&strings, 0, sizeof(strings));
    section_count++;
    ok = assemble(path, choice->platform == RPM_PLATFORM_PS1 ? RPM_MAGIC_PS1 : RPM_MAGIC_PS2, baked ? RPM_FLAG_LIGHTS_BAKED : 0, sections, section_count);
    if (ok) {
        if (baked) model_report_add(report, "The light was painted into the model, so it can no longer be moved or removed");
        if (lights_kept) model_report_add(report, "The lights are kept as separate data");
        if (collected.tangent_dropped || collected.second_uv_dropped) model_report_add(report, "Extra shading data (tangents, second picture map) was left out");
        if (s.nrm_enc == RPM_NRM_NONE && !baked) model_report_add(report, "Shading data was left out, so the model is shown without light");
        if (!s.keep_colors && !baked && has_real_colors(&collected)) model_report_add(report, "The colors painted on the points were left out");
        if (stats.over_influenced) model_report_add(report, "Some points were moved by more bones than allowed, so the strongest bones were kept");
        if (stats.uv_clamped || (collected.uv_out_of_range && s.uv_enc == RPM_UV_U8)) model_report_add(report, "Pictures that repeat (tile) cannot repeat on this console, so they stretch instead");
        if (collected.skins_merged) model_report_add(report, "The bones of several characters were joined into one set");
        if (ignored > 0) model_report_add(report, "Movement of parts that are not bones was left out");
        if (stats.fixed_overflow) model_report_add(report, "Some bones are too large or too small for this console and were limited");
        if (clip_count > 0) model_report_add(report, "Animations were saved at %d frames per second", s.anim_fps);
        if (!s.keep_all_slots && scene->material_count > 0) model_report_add(report, "Extra material pictures and shine values were left out");
        if (scene->animation_count > 0 && collected.bones.count == 0) model_report_add(report, "The animation was left out because the model has no bones");
    }
done:
    free_sections(sections, 6);
    byte_buf_free(&strings.data);
    rpm_clips_free(clips, clip_count);
    rpm_collected_free(&collected);
    return ok;
}
