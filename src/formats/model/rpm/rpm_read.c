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

#include "filesystem/path_utils.h"
#include "formats/model/model_io.h"
#include "formats/model/model_math.h"
#include "formats/model/rpm/rpm_internal.h"

static int image_for(model_scene_t *scene, const char *path) {
    int i;
    for (i = 0; i < scene->image_count; i++) if (strcmp(scene->images[i].path, path) == 0) return i;
    return model_scene_add_image(scene, path, path_utils_basename(path));
}

static int read_materials(const rpm_file_t *file, model_scene_t *scene) {
    const rpm_view_t *section = rpm_file_section(file, RPM_SECTION_MATERIALS);
    size_t count, i;
    int k, slot;
    if (section == NULL) return 1;
    if (section->size < 16) return 0;
    count = rpm_rd_u32(section->data);
    if (!rpm_range_ok(section->size, 16, count, RPM_MATERIAL_SIZE)) return 0;
    for (i = 0; i < count; i++) {
        const unsigned char *r = section->data + 16 + i * RPM_MATERIAL_SIZE;
        unsigned flags = rpm_rd_u32(r + 4);
        int index = model_scene_add_material(scene, rpm_file_string(file, rpm_rd_u32(r)));
        model_material_t *m;
        if (index < 0) return 0;
        m = &scene->materials[index];
        m->alpha_mode = (int)(flags & 15u) <= MODEL_ALPHA_BLEND ? (int)(flags & 15u) : MODEL_ALPHA_OPAQUE;
        m->double_sided = (flags & 16u) != 0;
        m->alpha_cutoff = rpm_rd_f32(r + 8);
        for (k = 0; k < 4; k++) m->base_color[k] = rpm_rd_f32(r + 16 + k * 4);
        for (k = 0; k < 3; k++) m->emissive[k] = rpm_rd_f32(r + 32 + k * 4);
        m->metallic = rpm_rd_f32(r + 44);
        m->roughness = rpm_rd_f32(r + 48);
        for (slot = 0; slot < MODEL_SLOT_COUNT; slot++) {
            const unsigned char *t = r + 80 + slot * 32;
            unsigned name = rpm_rd_u32(t);
            model_texture_t *texture = &m->slots[slot];
            if (name != 0) {
                const char *text = rpm_file_string(file, name);
                if (text[0] != '\0') texture->image = image_for(scene, text);
            }
            texture->uv_set = (int)rpm_rd_u32(t + 4);
            texture->offset[0] = rpm_rd_f32(t + 8);
            texture->offset[1] = rpm_rd_f32(t + 12);
            texture->scale[0] = rpm_rd_f32(t + 16);
            texture->scale[1] = rpm_rd_f32(t + 20);
            texture->rotation = rpm_rd_f32(t + 24);
            texture->repeat_u = (rpm_rd_u32(t + 28) & 1u) != 0;
            texture->repeat_v = (rpm_rd_u32(t + 28) & 2u) != 0;
        }
    }
    return 1;
}

static void direction_to_rotation(const float d[3], float q[4]) {
    float w = 1.0f - d[2];
    if (w < 1e-6f) {
        q[0] = 0.0f; q[1] = 1.0f; q[2] = 0.0f; q[3] = 0.0f;
        return;
    }
    q[0] = d[1]; q[1] = -d[0]; q[2] = 0.0f; q[3] = w;
    model_math_quat_normalize(q);
}

static int read_lights(const rpm_file_t *file, model_scene_t *scene) {
    const rpm_view_t *section = rpm_file_section(file, RPM_SECTION_LIGHTS);
    size_t count, i;
    int k;
    if (section == NULL) return 1;
    if (section->size < 16) return 0;
    count = rpm_rd_u32(section->data);
    if (!rpm_range_ok(section->size, 16, count, RPM_LIGHT_SIZE)) return 0;
    for (i = 0; i < count; i++) {
        const unsigned char *r = section->data + 16 + i * RPM_LIGHT_SIZE;
        model_light_t *light;
        model_node_t *node;
        float direction[3];
        int node_index = model_scene_add_node(scene, rpm_file_string(file, rpm_rd_u32(r)), -1);
        unsigned type = rpm_rd_u32(r + 4);
        if (node_index < 0) return 0;
        light = (model_light_t *)model_scene_grow((void **)&scene->lights, &scene->light_count, sizeof(model_light_t));
        if (light == NULL) return 0;
        snprintf(light->name, sizeof(light->name), "%s", scene->nodes[node_index].name);
        light->type = type <= MODEL_LIGHT_SPOT ? (int)type : MODEL_LIGHT_POINT;
        for (k = 0; k < 3; k++) light->color[k] = rpm_rd_f32(r + 8 + k * 4);
        light->intensity = rpm_rd_f32(r + 20);
        light->range = rpm_rd_f32(r + 24);
        light->inner_angle = rpm_rd_f32(r + 28);
        light->outer_angle = rpm_rd_f32(r + 32);
        node = &scene->nodes[node_index];
        node->light = scene->light_count - 1;
        for (k = 0; k < 3; k++) node->translation[k] = rpm_rd_f32(r + 40 + k * 4);
        for (k = 0; k < 3; k++) direction[k] = rpm_rd_f32(r + 56 + k * 4);
        direction_to_rotation(direction, node->rotation);
    }
    return 1;
}

model_scene_t *rpm_read(const char *path, model_report_t *report) {
    size_t size = 0;
    unsigned char *data = model_io_read(path, &size);
    rpm_file_t file;
    model_scene_t *scene;
    int bone_count = 0, first_node = 0, skin;
    if (data == NULL) return NULL;
    if (!rpm_file_open(data, size, &file)) {
        model_report_add(report, "This is not a valid model file for this console");
        free(data);
        return NULL;
    }
    scene = model_scene_create();
    if (scene == NULL) {
        free(data);
        return NULL;
    }
    path_utils_basename_no_ext(path, scene->source_name, sizeof(scene->source_name));
    skin = scene->skin_count;
    if (!read_materials(&file, scene) || !rpm_read_skeleton(&file, scene, &bone_count, &first_node) ||
        !rpm_read_meshes(&file, scene, bone_count > 0 ? skin : -1, bone_count, report) ||
        !rpm_read_animation(&file, scene, bone_count, first_node) || !read_lights(&file, scene)) {
        model_report_add(report, "The model file is damaged");
        model_scene_free(scene);
        free(data);
        return NULL;
    }
    if ((file.flags & RPM_FLAG_LIGHTS_BAKED) != 0) model_report_add(report, "The light is already painted into this model");
    free(data);
    return scene;
}
