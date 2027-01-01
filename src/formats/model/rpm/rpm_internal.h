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

#ifndef RPM_INTERNAL_H
#define RPM_INTERNAL_H

#include "formats/model/model_scene.h"
#include "formats/model/rpm/rpm_format.h"

#define RPM_MAX_BONES 255
#define RPM_MAX_SUBMESH_VERTICES 65535
#define RPM_POSE_FLOATS 10

typedef struct {
    int count;
    int skin_count;
    int *node;
    int *parent;
    int *node_to_bone;
    float *inverse_bind;
} rpm_bones_t;

typedef struct {
    int material;
    int skinned;
    int vertex_count;
    int index_count;
    float *position;
    float *normal;
    float *uv;
    float *color;
    unsigned char *bone;
    float *weight;
    unsigned int *index;
} rpm_soup_t;

typedef struct {
    rpm_bones_t bones;
    rpm_soup_t *soups;
    int soup_count;
    int soup_capacity;
    int uv_out_of_range;
    int tangent_dropped;
    int second_uv_dropped;
    int skins_merged;
    int synthetic_normals;
} rpm_collected_t;

typedef struct {
    char name[MODEL_NAME_MAX];
    float fps;
    float duration;
    int frame_count;
    float *pose;
} rpm_clip_t;

int rpm_collect(const model_scene_t *scene, rpm_collected_t *out);
void rpm_collected_free(rpm_collected_t *collected);
int rpm_bake_lights(const model_scene_t *scene, rpm_collected_t *collected);
int rpm_sample_clips(const model_scene_t *scene, const rpm_bones_t *bones, int fps, rpm_clip_t **clips, int *count, int *ignored_channels);
void rpm_clips_free(rpm_clip_t *clips, int count);

typedef struct {
    unsigned id;
    const unsigned char *data;
    size_t size;
    unsigned info;
} rpm_view_t;

typedef struct {
    int platform;
    unsigned flags;
    int count;
    rpm_view_t sections[16];
    const char *strings;
    size_t strings_size;
} rpm_file_t;

unsigned rpm_rd_u16(const unsigned char *p);
unsigned rpm_rd_u32(const unsigned char *p);
int rpm_rd_i16(const unsigned char *p);
float rpm_rd_f32(const unsigned char *p);
int rpm_range_ok(size_t total, size_t offset, size_t count, size_t stride);
int rpm_file_open(const unsigned char *data, size_t size, rpm_file_t *file);
const rpm_view_t *rpm_file_section(const rpm_file_t *file, unsigned id);
const char *rpm_file_string(const rpm_file_t *file, unsigned offset);
int rpm_read_skeleton(const rpm_file_t *file, model_scene_t *scene, int *bone_count, int *first_node);
int rpm_read_meshes(const rpm_file_t *file, model_scene_t *scene, int skin, int bone_count, model_report_t *report);
int rpm_read_animation(const rpm_file_t *file, model_scene_t *scene, int bone_count, int first_node);

#endif
