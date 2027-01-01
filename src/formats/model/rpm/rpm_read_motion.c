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

#include "formats/model/model_math.h"
#include "formats/model/rpm/rpm_internal.h"

static void read_fixed_matrix(const unsigned char *p, float unit, float out[16]) {
    int r, c;
    memset(out, 0, sizeof(float) * 16);
    for (r = 0; r < 3; r++) for (c = 0; c < 3; c++) out[c * 4 + r] = (float)rpm_rd_i16(p + (r * 3 + c) * 2) / 4096.0f;
    for (r = 0; r < 3; r++) out[12 + r] = (float)(int)rpm_rd_u32(p + 20 + r * 4) * unit;
    out[15] = 1.0f;
}

int rpm_read_skeleton(const rpm_file_t *file, model_scene_t *scene, int *bone_count, int *first_node) {
    const rpm_view_t *section = rpm_file_section(file, RPM_SECTION_SKELETON);
    size_t count, record_size;
    int encoding, i, k;
    float unit;
    model_skin_t *skin_data;
    *bone_count = 0;
    *first_node = scene->node_count;
    if (section == NULL) return 1;
    if (section->size < 16) return 0;
    count = rpm_rd_u32(section->data);
    encoding = (int)rpm_rd_u32(section->data + 4);
    unit = rpm_rd_f32(section->data + 8);
    record_size = encoding == RPM_POSE_F32 ? RPM_BONE_SIZE_F32 : RPM_BONE_SIZE_FIXED;
    if (encoding != RPM_POSE_F32 && encoding != RPM_POSE_FIXED) return 0;
    if (count == 0 || count > RPM_MAX_BONES || !rpm_range_ok(section->size, 16, count, record_size)) return 0;
    if (!(unit > 0.0f) || unit > 1e9f) return 0;
    skin_data = (model_skin_t *)model_scene_grow((void **)&scene->skins, &scene->skin_count, sizeof(model_skin_t));
    if (skin_data == NULL) return 0;
    snprintf(skin_data->name, sizeof(skin_data->name), "Skeleton");
    skin_data->joint_count = (int)count;
    skin_data->joint_nodes = (int *)calloc(count, sizeof(int));
    skin_data->inverse_bind = (float *)calloc(count * 16, sizeof(float));
    if (skin_data->joint_nodes == NULL || skin_data->inverse_bind == NULL) return 0;
    for (i = 0; i < (int)count; i++) {
        const unsigned char *record = section->data + 16 + (size_t)i * record_size;
        int parent = (int)rpm_rd_u32(record), node;
        float *ibm = skin_data->inverse_bind + i * 16;
        if (parent < -1 || parent >= i) return 0;
        node = model_scene_add_node(scene, rpm_file_string(file, rpm_rd_u32(record + 4)), parent < 0 ? -1 : *first_node + parent);
        if (node < 0) return 0;
        skin_data->joint_nodes[i] = node;
        if (encoding == RPM_POSE_F32) {
            model_node_t *n = &scene->nodes[node];
            for (k = 0; k < 3; k++) n->translation[k] = rpm_rd_f32(record + 8 + k * 4);
            for (k = 0; k < 4; k++) n->rotation[k] = rpm_rd_f32(record + 20 + k * 4);
            for (k = 0; k < 3; k++) n->scale[k] = rpm_rd_f32(record + 36 + k * 4);
            model_math_quat_normalize(n->rotation);
            memset(ibm, 0, sizeof(float) * 16);
            for (k = 0; k < 12; k++) ibm[(k % 4) * 4 + k / 4] = rpm_rd_f32(record + 48 + k * 4);
            ibm[15] = 1.0f;
        } else {
            float local[16];
            model_node_t *n = &scene->nodes[node];
            read_fixed_matrix(record + 8, unit, local);
            model_math_decompose(local, n->translation, n->rotation, n->scale);
            read_fixed_matrix(record + 40, unit, ibm);
        }
    }
    *bone_count = (int)count;
    return 1;
}

static void decode_pose(int encoding, int has_scale, float range, const unsigned char *p, float out[RPM_POSE_FLOATS]) {
    int k;
    if (encoding == RPM_ANIM_F32) {
        for (k = 0; k < RPM_POSE_FLOATS; k++) out[k] = rpm_rd_f32(p + k * 4);
    } else if (encoding == RPM_ANIM_QUANT) {
        for (k = 0; k < 3; k++) out[k] = (float)rpm_rd_i16(p + k * 2) / 32767.0f * range;
        for (k = 0; k < 4; k++) out[3 + k] = (float)rpm_rd_i16(p + 6 + k * 2) / 32767.0f;
        for (k = 0; k < 3; k++) out[7 + k] = has_scale ? (float)rpm_rd_i16(p + 14 + k * 2) / 4096.0f : 1.0f;
    } else {
        float m[16];
        float t[3], q[4], s[3];
        int r, c;
        memset(m, 0, sizeof(m));
        for (r = 0; r < 3; r++) for (c = 0; c < 3; c++) m[c * 4 + r] = (float)rpm_rd_i16(p + (r * 3 + c) * 2) / 4096.0f;
        m[15] = 1.0f;
        model_math_decompose(m, t, q, s);
        for (k = 0; k < 3; k++) out[k] = (float)rpm_rd_i16(p + 18 + k * 2) / 32767.0f * range;
        for (k = 0; k < 4; k++) out[3 + k] = q[k];
        for (k = 0; k < 3; k++) out[7 + k] = s[k];
    }
    model_math_quat_normalize(out + 3);
}

static int clip_frame_size(int encoding, int has_scale) {
    if (encoding == RPM_ANIM_F32) return 40;
    if (encoding == RPM_ANIM_QUANT) return has_scale ? 20 : 14;
    if (encoding == RPM_ANIM_MATRIX) return 24;
    return 0;
}

static int add_channel(model_animation_t *clip, int node, int path, int frames, float fps, const float *values, int width) {
    model_channel_t *channel = (model_channel_t *)model_scene_grow((void **)&clip->channels, &clip->channel_count, sizeof(model_channel_t));
    int f;
    if (channel == NULL) return 0;
    channel->node = node;
    channel->path = path;
    channel->interpolation = MODEL_INTERP_LINEAR;
    channel->key_count = frames;
    channel->times = (float *)malloc(sizeof(float) * (size_t)frames);
    channel->values = (float *)malloc(sizeof(float) * (size_t)frames * (size_t)width);
    if (channel->times == NULL || channel->values == NULL) return 0;
    for (f = 0; f < frames; f++) channel->times[f] = (float)f / fps;
    memcpy(channel->values, values, sizeof(float) * (size_t)frames * (size_t)width);
    return 1;
}

static int build_clip(const rpm_file_t *file, const rpm_view_t *section, const unsigned char *record, int encoding, int bone_count, int first_node, model_scene_t *scene) {
    float fps = rpm_rd_f32(record + 4), range = rpm_rd_f32(record + 24);
    size_t frames = rpm_rd_u32(record + 8), bones = rpm_rd_u32(record + 12), data_off = rpm_rd_u32(record + 16);
    int has_scale = rpm_rd_u32(record + 20) != 0, frame_size = (int)rpm_rd_u32(record + 28), b, k;
    size_t f;
    float *pose, *t_values, *r_values, *s_values;
    model_animation_t *clip;
    int ok = 0;
    if (!(fps > 0.0f) || fps > 1000.0f || frames == 0 || frames > 100000 || (int)bones != bone_count) return 0;
    if (frame_size != clip_frame_size(encoding, has_scale)) return 0;
    if (!rpm_range_ok(section->size, data_off, frames * bones, (size_t)frame_size)) return 0;
    pose = (float *)malloc(sizeof(float) * RPM_POSE_FLOATS * frames * bones);
    t_values = (float *)malloc(sizeof(float) * 3 * frames);
    r_values = (float *)malloc(sizeof(float) * 4 * frames);
    s_values = (float *)malloc(sizeof(float) * 3 * frames);
    clip = (model_animation_t *)model_scene_grow((void **)&scene->animations, &scene->animation_count, sizeof(model_animation_t));
    if (pose == NULL || t_values == NULL || r_values == NULL || s_values == NULL || clip == NULL) goto done;
    snprintf(clip->name, sizeof(clip->name), "%s", rpm_file_string(file, rpm_rd_u32(record)));
    clip->duration = (float)(frames > 1 ? frames - 1 : 1) / fps;
    for (f = 0; f < frames * bones; f++) decode_pose(encoding, has_scale, range, section->data + data_off + f * (size_t)frame_size, pose + f * RPM_POSE_FLOATS);
    for (b = 0; b < bone_count; b++) {
        int scaled = 0;
        for (f = 0; f < frames; f++) {
            const float *p = pose + (f * bones + (size_t)b) * RPM_POSE_FLOATS;
            float *q = r_values + f * 4;
            memcpy(t_values + f * 3, p, sizeof(float) * 3);
            memcpy(q, p + 3, sizeof(float) * 4);
            if (f > 0 && q[0] * q[-4] + q[1] * q[-3] + q[2] * q[-2] + q[3] * q[-1] < 0.0f) for (k = 0; k < 4; k++) q[k] = -q[k];
            memcpy(s_values + f * 3, p + 7, sizeof(float) * 3);
            for (k = 0; k < 3; k++) if (fabsf(p[7 + k] - 1.0f) > 0.002f) scaled = 1;
        }
        if (!add_channel(clip, first_node + b, MODEL_PATH_TRANSLATION, (int)frames, fps, t_values, 3)) goto done;
        if (!add_channel(clip, first_node + b, MODEL_PATH_ROTATION, (int)frames, fps, r_values, 4)) goto done;
        if (scaled && !add_channel(clip, first_node + b, MODEL_PATH_SCALE, (int)frames, fps, s_values, 3)) goto done;
    }
    ok = 1;
done:
    free(pose);
    free(t_values);
    free(r_values);
    free(s_values);
    return ok;
}

int rpm_read_animation(const rpm_file_t *file, model_scene_t *scene, int bone_count, int first_node) {
    const rpm_view_t *section = rpm_file_section(file, RPM_SECTION_ANIMATION);
    size_t count, i;
    int encoding;
    if (section == NULL || bone_count <= 0) return 1;
    if (section->size < 16) return 0;
    count = rpm_rd_u32(section->data);
    encoding = (int)rpm_rd_u32(section->data + 4);
    if (!rpm_range_ok(section->size, 16, count, RPM_CLIP_SIZE)) return 0;
    for (i = 0; i < count; i++)
        if (!build_clip(file, section, section->data + 16 + i * RPM_CLIP_SIZE, encoding, bone_count, first_node, scene)) return 0;
    return 1;
}
