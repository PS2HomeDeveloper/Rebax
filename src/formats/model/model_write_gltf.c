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

#define CGLTF_WRITE_IMPLEMENTATION
#include "cgltf/cgltf_write.h"

#include "filesystem/rebax_fs.h"
#include "formats/model/model_write.h"

typedef struct {
    unsigned char *data;
    size_t size;
    size_t capacity;
    int failed;
} bin_t;

typedef struct {
    const model_scene_t *scene;
    cgltf_data data;
    cgltf_buffer buffer;
    bin_t bin;
    int accessor_count;
    int view_count;
    int texture_count;
    char **strings;
    int string_count;
} writer_t;

static void bin_reserve(bin_t *bin, size_t extra) {
    if (bin->failed) return;
    if (bin->size + extra > bin->capacity) {
        size_t capacity = bin->capacity == 0 ? 65536 : bin->capacity;
        unsigned char *grown;
        while (capacity < bin->size + extra) capacity *= 2;
        grown = (unsigned char *)realloc(bin->data, capacity);
        if (grown == NULL) {
            bin->failed = 1;
            return;
        }
        bin->data = grown;
        bin->capacity = capacity;
    }
}

static size_t bin_append(bin_t *bin, const void *data, size_t size) {
    size_t offset;
    bin_reserve(bin, size + 4);
    if (bin->failed) return 0;
    while (bin->size % 4 != 0) bin->data[bin->size++] = 0;
    offset = bin->size;
    memcpy(bin->data + bin->size, data, size);
    bin->size += size;
    return offset;
}

static char *keep_string(writer_t *w, const char *text) {
    char *copy = (char *)malloc(strlen(text) + 1);
    if (copy == NULL) return NULL;
    strcpy(copy, text);
    w->strings[w->string_count++] = copy;
    return copy;
}

static char *encode_uri(writer_t *w, const char *path) {
    char *out = (char *)malloc(strlen(path) * 3 + 1);
    char *cursor = out;
    if (out == NULL) return NULL;
    for (; *path != '\0'; path++) {
        unsigned char c = (unsigned char)*path;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '/' || c == '~') *cursor++ = (char)c;
        else cursor += sprintf(cursor, "%%%02X", c);
    }
    *cursor = '\0';
    w->strings[w->string_count++] = out;
    return out;
}

static cgltf_accessor *add_accessor(writer_t *w, const void *bytes, size_t size, cgltf_component_type component, cgltf_type type, size_t count, cgltf_buffer_view_type target, const float *min, const float *max, int dim) {
    cgltf_accessor *accessor = &w->data.accessors[w->accessor_count++];
    cgltf_buffer_view *view = &w->data.buffer_views[w->view_count++];
    view->buffer = &w->buffer;
    view->offset = bin_append(&w->bin, bytes, size);
    view->size = size;
    view->type = target;
    accessor->buffer_view = view;
    accessor->component_type = component;
    accessor->type = type;
    accessor->count = count;
    if (min != NULL && max != NULL) {
        int i;
        accessor->has_min = accessor->has_max = 1;
        for (i = 0; i < dim; i++) {
            accessor->min[i] = min[i];
            accessor->max[i] = max[i];
        }
    }
    return accessor;
}

static cgltf_accessor *add_floats(writer_t *w, const float *values, int count, int components, cgltf_buffer_view_type target, int bounds) {
    cgltf_type type = components == 1 ? cgltf_type_scalar : (components == 2 ? cgltf_type_vec2 : (components == 3 ? cgltf_type_vec3 : cgltf_type_vec4));
    float min[4] = { 0, 0, 0, 0 }, max[4] = { 0, 0, 0, 0 };
    int i, k;
    if (bounds && count > 0) {
        for (k = 0; k < components; k++) min[k] = max[k] = values[k];
        for (i = 1; i < count; i++)
            for (k = 0; k < components; k++) {
                float v = values[i * components + k];
                if (v < min[k]) min[k] = v;
                if (v > max[k]) max[k] = v;
            }
    }
    return add_accessor(w, values, sizeof(float) * (size_t)count * (size_t)components, cgltf_component_type_r_32f, type, (size_t)count, target, bounds ? min : NULL, bounds ? max : NULL, components);
}

static void add_attribute(cgltf_primitive *primitive, const char *name, cgltf_attribute_type type, int index, cgltf_accessor *accessor) {
    cgltf_attribute *attribute = &primitive->attributes[primitive->attributes_count++];
    attribute->name = (char *)name;
    attribute->type = type;
    attribute->index = index;
    attribute->data = accessor;
}

static int write_primitive(writer_t *w, const model_primitive_t *src, cgltf_primitive *out) {
    int count = src->vertex_count, i;
    out->type = cgltf_primitive_type_triangles;
    out->attributes = (cgltf_attribute *)calloc(8, sizeof(cgltf_attribute));
    if (out->attributes == NULL) return 0;
    out->material = src->material >= 0 && src->material < w->scene->material_count ? &w->data.materials[src->material] : NULL;
    add_attribute(out, "POSITION", cgltf_attribute_type_position, 0, add_floats(w, src->position, count, 3, cgltf_buffer_view_type_vertices, 1));
    if (src->normal != NULL) add_attribute(out, "NORMAL", cgltf_attribute_type_normal, 0, add_floats(w, src->normal, count, 3, cgltf_buffer_view_type_vertices, 0));
    if (src->tangent != NULL) add_attribute(out, "TANGENT", cgltf_attribute_type_tangent, 0, add_floats(w, src->tangent, count, 4, cgltf_buffer_view_type_vertices, 0));
    if (src->uv0 != NULL) add_attribute(out, "TEXCOORD_0", cgltf_attribute_type_texcoord, 0, add_floats(w, src->uv0, count, 2, cgltf_buffer_view_type_vertices, 0));
    if (src->uv1 != NULL) add_attribute(out, "TEXCOORD_1", cgltf_attribute_type_texcoord, 1, add_floats(w, src->uv1, count, 2, cgltf_buffer_view_type_vertices, 0));
    if (src->color != NULL) add_attribute(out, "COLOR_0", cgltf_attribute_type_color, 0, add_floats(w, src->color, count, 4, cgltf_buffer_view_type_vertices, 0));
    if (src->joints != NULL && src->weights != NULL) {
        add_attribute(out, "JOINTS_0", cgltf_attribute_type_joints, 0,
                      add_accessor(w, src->joints, sizeof(unsigned short) * 4 * (size_t)count, cgltf_component_type_r_16u, cgltf_type_vec4, (size_t)count, cgltf_buffer_view_type_vertices, NULL, NULL, 0));
        add_attribute(out, "WEIGHTS_0", cgltf_attribute_type_weights, 0, add_floats(w, src->weights, count, 4, cgltf_buffer_view_type_vertices, 0));
    }
    if (src->index_count > 0) {
        if (count > 65535) {
            out->indices = add_accessor(w, src->indices, sizeof(unsigned int) * (size_t)src->index_count, cgltf_component_type_r_32u, cgltf_type_scalar, (size_t)src->index_count, cgltf_buffer_view_type_indices, NULL, NULL, 0);
        } else {
            unsigned short *small = (unsigned short *)malloc(sizeof(unsigned short) * (size_t)src->index_count);
            if (small == NULL) return 0;
            for (i = 0; i < src->index_count; i++) small[i] = (unsigned short)src->indices[i];
            out->indices = add_accessor(w, small, sizeof(unsigned short) * (size_t)src->index_count, cgltf_component_type_r_16u, cgltf_type_scalar, (size_t)src->index_count, cgltf_buffer_view_type_indices, NULL, NULL, 0);
            free(small);
        }
    }
    return 1;
}

static int detect_mime(const unsigned char *data, size_t size, const char **mime) {
    if (size >= 8 && memcmp(data, "\x89PNG", 4) == 0) { *mime = "image/png"; return 1; }
    if (size >= 3 && data[0] == 0xFF && data[1] == 0xD8) { *mime = "image/jpeg"; return 1; }
    return 0;
}

static void write_images(writer_t *w, model_report_t *report) {
    int i;
    for (i = 0; i < w->scene->image_count; i++) {
        const model_image_t *src = &w->scene->images[i];
        cgltf_image *image = &w->data.images[i];
        const char *mime = NULL;
        image->name = keep_string(w, src->name);
        if (src->data != NULL && src->size > 0 && detect_mime(src->data, src->size, &mime)) {
            cgltf_buffer_view *view = &w->data.buffer_views[w->view_count++];
            view->buffer = &w->buffer;
            view->offset = bin_append(&w->bin, src->data, src->size);
            view->size = src->size;
            image->buffer_view = view;
            image->mime_type = (char *)mime;
        } else {
            if (src->data != NULL && src->size > 0)
                model_report_add(report, "Image '%s' is not PNG or JPEG, so it was written as a file name only", src->name);
            image->uri = encode_uri(w, src->path[0] != '\0' ? src->path : src->name);
        }
    }
}

static void write_slot(writer_t *w, const model_texture_t *slot, cgltf_texture_view *view) {
    cgltf_texture *texture;
    if (slot->image < 0 || slot->image >= w->scene->image_count) return;
    texture = &w->data.textures[w->texture_count++];
    texture->image = &w->data.images[slot->image];
    texture->sampler = &w->data.samplers[(slot->repeat_u ? 0 : 1) + (slot->repeat_v ? 0 : 2)];
    view->texture = texture;
    view->texcoord = slot->uv_set;
    view->scale = 1.0f;
    if (slot->offset[0] != 0.0f || slot->offset[1] != 0.0f || slot->scale[0] != 1.0f || slot->scale[1] != 1.0f || slot->rotation != 0.0f) {
        view->has_transform = 1;
        view->transform.offset[0] = slot->offset[0];
        view->transform.offset[1] = slot->offset[1];
        view->transform.scale[0] = slot->scale[0];
        view->transform.scale[1] = slot->scale[1];
        view->transform.rotation = slot->rotation;
    }
}

static void write_materials(writer_t *w) {
    int i, s;
    for (s = 0; s < 4; s++) {
        cgltf_sampler *sampler = &w->data.samplers[s];
        sampler->mag_filter = cgltf_filter_type_linear;
        sampler->min_filter = cgltf_filter_type_linear_mipmap_linear;
        sampler->wrap_s = (s & 1) ? cgltf_wrap_mode_clamp_to_edge : cgltf_wrap_mode_repeat;
        sampler->wrap_t = (s & 2) ? cgltf_wrap_mode_clamp_to_edge : cgltf_wrap_mode_repeat;
    }
    for (i = 0; i < w->scene->material_count; i++) {
        const model_material_t *src = &w->scene->materials[i];
        cgltf_material *m = &w->data.materials[i];
        m->name = keep_string(w, src->name);
        m->has_pbr_metallic_roughness = 1;
        memcpy(m->pbr_metallic_roughness.base_color_factor, src->base_color, sizeof(float) * 4);
        m->pbr_metallic_roughness.metallic_factor = src->metallic;
        m->pbr_metallic_roughness.roughness_factor = src->roughness;
        memcpy(m->emissive_factor, src->emissive, sizeof(float) * 3);
        m->alpha_cutoff = src->alpha_cutoff;
        m->alpha_mode = src->alpha_mode == MODEL_ALPHA_MASK ? cgltf_alpha_mode_mask : (src->alpha_mode == MODEL_ALPHA_BLEND ? cgltf_alpha_mode_blend : cgltf_alpha_mode_opaque);
        m->double_sided = src->double_sided;
        write_slot(w, &src->slots[MODEL_SLOT_BASE], &m->pbr_metallic_roughness.base_color_texture);
        write_slot(w, &src->slots[MODEL_SLOT_METAL_ROUGH], &m->pbr_metallic_roughness.metallic_roughness_texture);
        write_slot(w, &src->slots[MODEL_SLOT_NORMAL], &m->normal_texture);
        write_slot(w, &src->slots[MODEL_SLOT_OCCLUSION], &m->occlusion_texture);
        write_slot(w, &src->slots[MODEL_SLOT_EMISSIVE], &m->emissive_texture);
        if (src->emissive[0] != 0.0f || src->emissive[1] != 0.0f || src->emissive[2] != 0.0f) {
            m->emissive_factor[0] = src->emissive[0] > 1.0f ? 1.0f : src->emissive[0];
            m->emissive_factor[1] = src->emissive[1] > 1.0f ? 1.0f : src->emissive[1];
            m->emissive_factor[2] = src->emissive[2] > 1.0f ? 1.0f : src->emissive[2];
        }
    }
}

static int write_nodes(writer_t *w) {
    const model_scene_t *scene = w->scene;
    int i, roots = 0;
    int *child_count = (int *)calloc((size_t)(scene->node_count > 0 ? scene->node_count : 1), sizeof(int));
    int *filled = (int *)calloc((size_t)(scene->node_count > 0 ? scene->node_count : 1), sizeof(int));
    cgltf_scene *out_scene = &w->data.scenes[0];
    if (child_count == NULL || filled == NULL) { free(child_count); free(filled); return 0; }
    for (i = 0; i < scene->node_count; i++) {
        int parent = scene->nodes[i].parent;
        if (parent >= 0 && parent < scene->node_count && parent != i) child_count[parent]++;
        else roots++;
    }
    out_scene->nodes = (cgltf_node **)calloc((size_t)(roots > 0 ? roots : 1), sizeof(cgltf_node *));
    roots = 0;
    for (i = 0; i < scene->node_count; i++) {
        const model_node_t *src = &scene->nodes[i];
        cgltf_node *node = &w->data.nodes[i];
        node->name = keep_string(w, src->name);
        if (child_count[i] > 0) node->children = (cgltf_node **)calloc((size_t)child_count[i], sizeof(cgltf_node *));
        if (src->translation[0] != 0.0f || src->translation[1] != 0.0f || src->translation[2] != 0.0f) {
            node->has_translation = 1;
            memcpy(node->translation, src->translation, sizeof(float) * 3);
        }
        if (src->rotation[0] != 0.0f || src->rotation[1] != 0.0f || src->rotation[2] != 0.0f || src->rotation[3] != 1.0f) {
            node->has_rotation = 1;
            memcpy(node->rotation, src->rotation, sizeof(float) * 4);
        }
        if (src->scale[0] != 1.0f || src->scale[1] != 1.0f || src->scale[2] != 1.0f) {
            node->has_scale = 1;
            memcpy(node->scale, src->scale, sizeof(float) * 3);
        }
        if (src->mesh >= 0 && src->mesh < scene->mesh_count) node->mesh = &w->data.meshes[src->mesh];
        if (src->skin >= 0 && src->skin < scene->skin_count) node->skin = &w->data.skins[src->skin];
        if (src->light >= 0 && src->light < scene->light_count) node->light = &w->data.lights[src->light];
    }
    for (i = 0; i < scene->node_count; i++) {
        int parent = scene->nodes[i].parent;
        if (parent >= 0 && parent < scene->node_count && parent != i) {
            cgltf_node *p = &w->data.nodes[parent];
            p->children[filled[parent]++] = &w->data.nodes[i];
            p->children_count = (cgltf_size)filled[parent];
            w->data.nodes[i].parent = p;
        } else {
            out_scene->nodes[roots++] = &w->data.nodes[i];
        }
    }
    out_scene->nodes_count = (cgltf_size)roots;
    free(child_count);
    free(filled);
    return 1;
}

static void write_skins(writer_t *w) {
    int i, j;
    for (i = 0; i < w->scene->skin_count; i++) {
        const model_skin_t *src = &w->scene->skins[i];
        cgltf_skin *skin = &w->data.skins[i];
        skin->name = keep_string(w, src->name);
        skin->joints = (cgltf_node **)calloc((size_t)(src->joint_count > 0 ? src->joint_count : 1), sizeof(cgltf_node *));
        skin->joints_count = (cgltf_size)src->joint_count;
        for (j = 0; j < src->joint_count; j++) {
            int node = src->joint_nodes[j];
            skin->joints[j] = &w->data.nodes[node >= 0 && node < w->scene->node_count ? node : 0];
        }
        if (src->joint_count > 0)
            skin->inverse_bind_matrices = add_accessor(w, src->inverse_bind, sizeof(float) * 16 * (size_t)src->joint_count, cgltf_component_type_r_32f, cgltf_type_mat4, (size_t)src->joint_count, cgltf_buffer_view_type_invalid, NULL, NULL, 0);
    }
}

static void write_animations(writer_t *w) {
    int i, c;
    for (i = 0; i < w->scene->animation_count; i++) {
        const model_animation_t *src = &w->scene->animations[i];
        cgltf_animation *animation = &w->data.animations[i];
        int used = 0;
        animation->name = keep_string(w, src->name);
        animation->samplers = (cgltf_animation_sampler *)calloc((size_t)(src->channel_count > 0 ? src->channel_count : 1), sizeof(cgltf_animation_sampler));
        animation->channels = (cgltf_animation_channel *)calloc((size_t)(src->channel_count > 0 ? src->channel_count : 1), sizeof(cgltf_animation_channel));
        for (c = 0; c < src->channel_count; c++) {
            const model_channel_t *channel = &src->channels[c];
            int components = channel->path == MODEL_PATH_ROTATION ? 4 : 3;
            cgltf_animation_sampler *sampler = &animation->samplers[used];
            cgltf_animation_channel *out = &animation->channels[used];
            if (channel->node < 0 || channel->node >= w->scene->node_count || channel->key_count <= 0) continue;
            sampler->input = add_floats(w, channel->times, channel->key_count, 1, cgltf_buffer_view_type_invalid, 1);
            sampler->output = add_floats(w, channel->values, channel->key_count, components, cgltf_buffer_view_type_invalid, 0);
            sampler->interpolation = channel->interpolation == MODEL_INTERP_STEP ? cgltf_interpolation_type_step : cgltf_interpolation_type_linear;
            out->sampler = sampler;
            out->target_node = &w->data.nodes[channel->node];
            out->target_path = channel->path == MODEL_PATH_TRANSLATION ? cgltf_animation_path_type_translation : (channel->path == MODEL_PATH_ROTATION ? cgltf_animation_path_type_rotation : cgltf_animation_path_type_scale);
            used++;
        }
        animation->samplers_count = (cgltf_size)used;
        animation->channels_count = (cgltf_size)used;
    }
}

static void put_u32(unsigned char *out, unsigned int value) {
    out[0] = (unsigned char)(value & 0xFF);
    out[1] = (unsigned char)((value >> 8) & 0xFF);
    out[2] = (unsigned char)((value >> 16) & 0xFF);
    out[3] = (unsigned char)((value >> 24) & 0xFF);
}

static void release(writer_t *w) {
    int i;
    for (i = 0; i < w->string_count; i++) free(w->strings[i]);
    free(w->strings);
    for (i = 0; i < (int)w->data.meshes_count; i++) {
        cgltf_size p;
        for (p = 0; p < w->data.meshes[i].primitives_count; p++) free(w->data.meshes[i].primitives[p].attributes);
        free(w->data.meshes[i].primitives);
    }
    for (i = 0; i < (int)w->data.nodes_count; i++) free(w->data.nodes[i].children);
    for (i = 0; i < (int)w->data.skins_count; i++) free(w->data.skins[i].joints);
    for (i = 0; i < (int)w->data.animations_count; i++) {
        free(w->data.animations[i].samplers);
        free(w->data.animations[i].channels);
    }
    if (w->data.scenes != NULL) free(w->data.scenes[0].nodes);
    free(w->data.meshes);
    free(w->data.materials);
    free(w->data.accessors);
    free(w->data.buffer_views);
    free(w->data.images);
    free(w->data.textures);
    free(w->data.samplers);
    free(w->data.skins);
    free(w->data.lights);
    free(w->data.nodes);
    free(w->data.scenes);
    free(w->data.animations);
    free(w->bin.data);
}

int model_write_glb(const model_scene_t *scene, const char *path, model_report_t *report) {
    writer_t w;
    int i, p, accessor_bound = 0, ok = 0;
    cgltf_options options;
    cgltf_size json_size, json_padded;
    char *json = NULL;
    unsigned char *file = NULL;
    size_t total, bin_padded;
    memset(&w, 0, sizeof(w));
    memset(&options, 0, sizeof(options));
    w.scene = scene;
    for (i = 0; i < scene->mesh_count; i++) accessor_bound += scene->meshes[i].primitive_count * 9;
    accessor_bound += scene->skin_count;
    for (i = 0; i < scene->animation_count; i++) accessor_bound += scene->animations[i].channel_count * 2;
    w.data.meshes_count = (cgltf_size)scene->mesh_count;
    w.data.materials_count = (cgltf_size)scene->material_count;
    w.data.accessors_count = (cgltf_size)accessor_bound;
    w.data.buffer_views_count = (cgltf_size)(accessor_bound + scene->image_count);
    w.data.images_count = (cgltf_size)scene->image_count;
    w.data.textures_count = (cgltf_size)scene->material_count * MODEL_SLOT_COUNT;
    w.data.samplers_count = 4;
    w.data.skins_count = (cgltf_size)scene->skin_count;
    w.data.lights_count = (cgltf_size)scene->light_count;
    w.data.nodes_count = (cgltf_size)scene->node_count;
    w.data.animations_count = (cgltf_size)scene->animation_count;
    w.data.scenes_count = 1;
#define ALLOC(field, type, count) w.data.field = (type *)calloc((count) > 0 ? (count) : 1, sizeof(type))
    ALLOC(meshes, cgltf_mesh, w.data.meshes_count);
    ALLOC(materials, cgltf_material, w.data.materials_count);
    ALLOC(accessors, cgltf_accessor, w.data.accessors_count);
    ALLOC(buffer_views, cgltf_buffer_view, w.data.buffer_views_count);
    ALLOC(images, cgltf_image, w.data.images_count);
    ALLOC(textures, cgltf_texture, w.data.textures_count);
    ALLOC(samplers, cgltf_sampler, w.data.samplers_count);
    ALLOC(skins, cgltf_skin, w.data.skins_count);
    ALLOC(lights, cgltf_light, w.data.lights_count);
    ALLOC(nodes, cgltf_node, w.data.nodes_count);
    ALLOC(animations, cgltf_animation, w.data.animations_count);
    ALLOC(scenes, cgltf_scene, w.data.scenes_count);
#undef ALLOC
    w.strings = (char **)calloc((size_t)(scene->node_count + scene->material_count + scene->image_count * 2 + scene->skin_count + scene->animation_count + 16), sizeof(char *));
    if (w.data.meshes == NULL || w.data.materials == NULL || w.data.accessors == NULL || w.data.buffer_views == NULL || w.data.images == NULL || w.data.textures == NULL ||
        w.data.samplers == NULL || w.data.skins == NULL || w.data.lights == NULL || w.data.nodes == NULL || w.data.animations == NULL || w.data.scenes == NULL || w.strings == NULL)
        goto done;
    w.data.asset.version = "2.0";
    w.data.asset.generator = "Rebax";
    w.data.scene = &w.data.scenes[0];
    w.buffer.uri = NULL;
    write_images(&w, report);
    write_materials(&w);
    for (i = 0; i < scene->light_count; i++) {
        const model_light_t *src = &scene->lights[i];
        cgltf_light *light = &w.data.lights[i];
        light->name = keep_string(&w, src->name);
        light->type = src->type == MODEL_LIGHT_DIRECTIONAL ? cgltf_light_type_directional : (src->type == MODEL_LIGHT_SPOT ? cgltf_light_type_spot : cgltf_light_type_point);
        memcpy(light->color, src->color, sizeof(float) * 3);
        light->intensity = src->intensity;
        light->range = src->range;
        light->spot_inner_cone_angle = src->inner_angle;
        light->spot_outer_cone_angle = src->outer_angle > 0.0f ? src->outer_angle : 0.785398f;
    }
    for (i = 0; i < scene->mesh_count; i++) {
        cgltf_mesh *mesh = &w.data.meshes[i];
        mesh->name = keep_string(&w, scene->meshes[i].name);
        mesh->primitives = (cgltf_primitive *)calloc((size_t)(scene->meshes[i].primitive_count > 0 ? scene->meshes[i].primitive_count : 1), sizeof(cgltf_primitive));
        if (mesh->primitives == NULL) goto done;
        mesh->primitives_count = (cgltf_size)scene->meshes[i].primitive_count;
        for (p = 0; p < scene->meshes[i].primitive_count; p++)
            if (!write_primitive(&w, &scene->meshes[i].primitives[p], &mesh->primitives[p])) goto done;
    }
    if (!write_nodes(&w)) goto done;
    write_skins(&w);
    write_animations(&w);
    w.data.accessors_count = (cgltf_size)w.accessor_count;
    w.data.buffer_views_count = (cgltf_size)w.view_count;
    w.data.textures_count = (cgltf_size)w.texture_count;
    if (w.bin.failed) goto done;
    if (w.bin.size > 0) {
        w.buffer.size = w.bin.size;
        w.data.buffers = &w.buffer;
        w.data.buffers_count = 1;
    } else {
        w.data.buffer_views_count = 0;
    }
    json_size = cgltf_write(&options, NULL, 0, &w.data);
    json = (char *)malloc(json_size + 8);
    if (json == NULL) goto done;
    json_size = cgltf_write(&options, json, json_size, &w.data);
    if (json_size > 0 && json[json_size - 1] == '\0') json_size--;
    json_padded = (json_size + 3) & ~(cgltf_size)3;
    bin_padded = (w.bin.size + 3) & ~(size_t)3;
    total = 12 + 8 + json_padded + (bin_padded > 0 ? 8 + bin_padded : 0);
    file = (unsigned char *)calloc(total, 1);
    if (file == NULL) goto done;
    put_u32(file, 0x46546C67u);
    put_u32(file + 4, 2u);
    put_u32(file + 8, (unsigned int)total);
    put_u32(file + 12, (unsigned int)json_padded);
    put_u32(file + 16, 0x4E4F534Au);
    memcpy(file + 20, json, json_size);
    memset(file + 20 + json_size, ' ', json_padded - json_size);
    if (bin_padded > 0) {
        unsigned char *chunk = file + 20 + json_padded;
        put_u32(chunk, (unsigned int)bin_padded);
        put_u32(chunk + 4, 0x004E4942u);
        memcpy(chunk + 8, w.bin.data, w.bin.size);
    }
    ok = rebax_fs_write_atomic(path, file, total);
    if (scene->extra_count > 0) model_report_add(report, "Extra notes stored with the model were not saved in GLB");
done:
    free(json);
    free(file);
    release(&w);
    return ok;
}
