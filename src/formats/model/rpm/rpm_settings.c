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

#include <string.h>
#include <strings.h>

#include "formats/model/rpm/rpm_format.h"

void rpm_choice_default(int platform, rpm_choice_t *choice) {
    int i;
    choice->platform = platform;
    for (i = 0; i < RPM_SECTION_KIND_COUNT; i++) choice->preset[i] = RPM_PRESET_BALANCED;
}

static int pick(int preset, int best, int balanced, int fast) {
    return preset == RPM_PRESET_BEST ? best : (preset == RPM_PRESET_BALANCED ? balanced : fast);
}

void rpm_settings_from_choice(const rpm_choice_t *choice, rpm_settings_t *s) {
    int ps2 = choice->platform == RPM_PLATFORM_PS2;
    int mesh = choice->preset[RPM_SECTION_KIND_MESH], skin = choice->preset[RPM_SECTION_KIND_SKIN], anim = choice->preset[RPM_SECTION_KIND_ANIMATION];
    int look = choice->preset[RPM_SECTION_KIND_LOOK], lights = choice->preset[RPM_SECTION_KIND_LIGHTS];
    memset(s, 0, sizeof(*s));
    s->platform = choice->platform;
    s->pos_enc = ps2 ? pick(mesh, RPM_POS_F32, RPM_POS_I16, RPM_POS_I16) : RPM_POS_I16;
    s->nrm_enc = ps2 ? pick(mesh, RPM_NRM_F32, RPM_NRM_I8, RPM_NRM_NONE) : pick(mesh, RPM_NRM_I8, RPM_NRM_NONE, RPM_NRM_NONE);
    s->uv_enc = ps2 ? pick(mesh, RPM_UV_F32, RPM_UV_I16, RPM_UV_I16) : RPM_UV_U8;
    s->keep_colors = ps2 ? 1 : pick(mesh, 1, 1, 0);
    s->influences = ps2 ? pick(skin, 4, 2, 1) : pick(skin, 2, 1, 1);
    s->pose_enc = ps2 ? RPM_POSE_F32 : RPM_POSE_FIXED;
    if (ps2) {
        s->anim_fps = pick(anim, 60, 30, 15);
        s->anim_enc = pick(anim, RPM_ANIM_F32, RPM_ANIM_QUANT, RPM_ANIM_QUANT);
    } else {
        s->anim_fps = pick(anim, 30, 15, 10);
        s->anim_enc = pick(anim, RPM_ANIM_QUANT, RPM_ANIM_MATRIX, RPM_ANIM_MATRIX);
    }
    s->keep_all_slots = look != RPM_PRESET_FAST;
    s->tex_max = ps2 ? pick(look, 512, 256, 128) : pick(look, 256, 128, 64);
    s->tex_bits = ps2 ? pick(look, 24, 8, 4) : pick(look, 16, 8, 4);
    s->bake_lights = lights != RPM_PRESET_BEST;
}

const char *rpm_section_name(int kind) {
    static const char *names[RPM_SECTION_KIND_COUNT] = { "Shape", "Bones", "Motion", "Look", "Lights" };
    return kind >= 0 && kind < RPM_SECTION_KIND_COUNT ? names[kind] : "";
}

const char *rpm_preset_name(int preset) {
    static const char *names[RPM_PRESET_COUNT] = { "Best quality", "Balanced", "Fastest" };
    return preset >= 0 && preset < RPM_PRESET_COUNT ? names[preset] : "";
}

const char *rpm_preset_hint(int platform, int kind, int preset) {
    static const char *hints[RPM_SECTION_KIND_COUNT][RPM_PRESET_COUNT] = {
        { "Full detail and shading data", "Compact, looks almost the same", "Smallest and quickest to draw" },
        { "Smooth bending at the joints", "Good bending, lighter", "Simple bending, quickest" },
        { "Smoothest movement", "Smooth enough, lighter", "Lightest and quickest" },
        { "Sharp pictures", "Medium pictures", "Small pictures" },
        { "Keep the lights as they are", "Paint the light into the model", "Paint the light into the model" }
    };
    (void)platform;
    return kind >= 0 && kind < RPM_SECTION_KIND_COUNT && preset >= 0 && preset < RPM_PRESET_COUNT ? hints[kind][preset] : "";
}

int rpm_platform_of_path(const char *path) {
    const char *dot = path != NULL ? strrchr(path, '.') : NULL;
    if (dot == NULL) return 0;
    if (strcasecmp(dot, ".rp1m") == 0) return RPM_PLATFORM_PS1;
    if (strcasecmp(dot, ".rp2m") == 0) return RPM_PLATFORM_PS2;
    return 0;
}

const char *rpm_extension_for_platform(int platform) {
    return platform == RPM_PLATFORM_PS1 ? ".rp1m" : ".rp2m";
}

const char *rpm_texture_extension(int platform) {
    return platform == RPM_PLATFORM_PS1 ? ".tim" : ".tm2";
}

void rpm_inspect(const model_scene_t *scene, rpm_info_t *info) {
    int i, m, p;
    memset(info, 0, sizeof(*info));
    for (i = 0; i < scene->node_count; i++) {
        const model_node_t *node = &scene->nodes[i];
        if (node->mesh >= 0 && node->mesh < scene->mesh_count) info->has_mesh = 1;
        if (node->skin >= 0) info->has_skin = 1;
        if (node->light >= 0) info->has_lights = 1;
    }
    for (m = 0; m < scene->mesh_count; m++)
        for (p = 0; p < scene->meshes[m].primitive_count; p++)
            if (scene->meshes[m].primitives[p].vertex_count > 0) info->has_mesh = 1;
    info->has_animation = scene->animation_count > 0 && info->has_skin;
    info->has_look = scene->material_count > 0;
    info->image_count = scene->image_count;
    for (i = 0; i < scene->image_count; i++)
        if (scene->images[i].data != NULL) info->embedded_count++;
}
