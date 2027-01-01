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

#ifndef RPM_FORMAT_H
#define RPM_FORMAT_H

#include "formats/model/model_scene.h"

#define RPM_FOURCC(a, b, c, d) ((unsigned)(a) | ((unsigned)(b) << 8) | ((unsigned)(c) << 16) | ((unsigned)(d) << 24))
#define RPM_MAGIC_PS1 RPM_FOURCC('R', 'P', '1', 'M')
#define RPM_MAGIC_PS2 RPM_FOURCC('R', 'P', '2', 'M')
#define RPM_VERSION 1

#define RPM_SECTION_STRINGS RPM_FOURCC('S', 'T', 'R', 'S')
#define RPM_SECTION_MESH RPM_FOURCC('M', 'E', 'S', 'H')
#define RPM_SECTION_SKELETON RPM_FOURCC('S', 'K', 'E', 'L')
#define RPM_SECTION_ANIMATION RPM_FOURCC('A', 'N', 'I', 'M')
#define RPM_SECTION_MATERIALS RPM_FOURCC('M', 'A', 'T', 'L')
#define RPM_SECTION_LIGHTS RPM_FOURCC('L', 'I', 'T', 'E')

#define RPM_FLAG_LIGHTS_BAKED 1u

enum { RPM_POS_F32 = 0, RPM_POS_I16 = 1 };
enum { RPM_NRM_NONE = 0, RPM_NRM_I8 = 1, RPM_NRM_F32 = 2 };
enum { RPM_UV_NONE = 0, RPM_UV_U8 = 1, RPM_UV_I16 = 2, RPM_UV_F32 = 3 };
enum { RPM_COL_NONE = 0, RPM_COL_U8 = 1 };
enum { RPM_SKIN_NONE = 0, RPM_SKIN_1 = 1, RPM_SKIN_2 = 2, RPM_SKIN_4 = 3 };
enum { RPM_POSE_F32 = 0, RPM_POSE_FIXED = 1 };
enum { RPM_ANIM_F32 = 0, RPM_ANIM_QUANT = 1, RPM_ANIM_MATRIX = 2 };

#define RPM_MESH_HEADER_SIZE 48
#define RPM_SUBMESH_SIZE 48
#define RPM_BONE_SIZE_F32 96
#define RPM_BONE_SIZE_FIXED 72
#define RPM_CLIP_SIZE 48
#define RPM_MATERIAL_SIZE 240
#define RPM_LIGHT_SIZE 96

enum { RPM_SECTION_KIND_MESH, RPM_SECTION_KIND_SKIN, RPM_SECTION_KIND_ANIMATION, RPM_SECTION_KIND_LOOK, RPM_SECTION_KIND_LIGHTS, RPM_SECTION_KIND_COUNT };
enum { RPM_PRESET_BEST, RPM_PRESET_BALANCED, RPM_PRESET_FAST, RPM_PRESET_COUNT };
enum { RPM_PLATFORM_PS1 = 1, RPM_PLATFORM_PS2 = 2 };

typedef struct {
    int platform;
    int preset[RPM_SECTION_KIND_COUNT];
} rpm_choice_t;

typedef struct {
    int platform;
    int pos_enc;
    int nrm_enc;
    int uv_enc;
    int keep_colors;
    int influences;
    int pose_enc;
    int anim_fps;
    int anim_enc;
    int keep_all_slots;
    int tex_max;
    int tex_bits;
    int bake_lights;
} rpm_settings_t;

typedef struct {
    int has_mesh;
    int has_skin;
    int has_animation;
    int has_look;
    int has_lights;
    int image_count;
    int embedded_count;
} rpm_info_t;

void rpm_settings_from_choice(const rpm_choice_t *choice, rpm_settings_t *settings);
void rpm_choice_default(int platform, rpm_choice_t *choice);
const char *rpm_section_name(int kind);
const char *rpm_preset_name(int preset);
const char *rpm_preset_hint(int platform, int kind, int preset);
void rpm_inspect(const model_scene_t *scene, rpm_info_t *info);
int rpm_platform_of_path(const char *path);
const char *rpm_extension_for_platform(int platform);
const char *rpm_texture_extension(int platform);

int rpm_write(const model_scene_t *scene, const char *path, const rpm_choice_t *choice, model_report_t *report);
model_scene_t *rpm_read(const char *path, model_report_t *report);

#endif
