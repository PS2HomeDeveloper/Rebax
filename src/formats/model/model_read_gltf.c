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

#define CGLTF_IMPLEMENTATION
#include "cgltf/cgltf.h"

#include "formats/model/model_read.h"

static int slot_texture(const cgltf_data *data, const cgltf_texture_view *view, model_texture_t *out) {
    if (view->texture == NULL || view->texture->image == NULL) return 0;
    out->image = (int)(view->texture->image - data->images);
    out->uv_set = view->texcoord;
    if (view->has_transform) {
        out->offset[0] = view->transform.offset[0];
        out->offset[1] = view->transform.offset[1];
        out->scale[0] = view->transform.scale[0];
        out->scale[1] = view->transform.scale[1];
        out->rotation = view->transform.rotation;
        if (view->transform.has_texcoord) out->uv_set = view->transform.texcoord;
    }
    if (view->texture->sampler != NULL) {
        out->repeat_u = view->texture->sampler->wrap_s != 33071;
        out->repeat_v = view->texture->sampler->wrap_t != 33071;
    }
    return 1;
}

static void read_images(const cgltf_data *data, model_scene_t *scene, model_report_t *report) {
    cgltf_size i;
    for (i = 0; i < data->images_count; i++) {
        const cgltf_image *image = &data->images[i];
        char name[MODEL_NAME_MAX], path[MODEL_PATH_MAX];
        int index;
        name[0] = path[0] = '\0';
        if (image->uri != NULL && strncmp(image->uri, "data:", 5) != 0) {
            const char *slash;
            snprintf(path, sizeof(path), "%s", image->uri);
            cgltf_decode_uri(path);
            slash = strrchr(path, '/');
            snprintf(name, sizeof(name), "%s", slash != NULL ? slash + 1 : path);
        } else {
            const char *extension = image->mime_type != NULL && strstr(image->mime_type, "jpeg") != NULL ? "jpg" : "png";
            if (image->name != NULL && strrchr(image->name, '.') != NULL) snprintf(name, sizeof(name), "%s", image->name);
            else if (image->name != NULL && image->name[0] != '\0') snprintf(name, sizeof(name), "%s.%s", image->name, extension);
            else snprintf(name, sizeof(name), "image_%d.%s", (int)i, extension);
        }
        index = model_scene_add_image(scene, path, name);
        if (index < 0) continue;
        if (path[0] == '\0') {
            if (image->buffer_view != NULL && image->buffer_view->buffer->data != NULL) {
                const unsigned char *source = (const unsigned char *)image->buffer_view->buffer->data + image->buffer_view->offset;
                scene->images[index].data = (unsigned char *)malloc(image->buffer_view->size);
                if (scene->images[index].data != NULL) {
                    memcpy(scene->images[index].data, source, image->buffer_view->size);
                    scene->images[index].size = image->buffer_view->size;
                }
            } else {
                model_report_add(report, "Image %d is stored in an unsupported way and was skipped", (int)i);
            }
        }
    }
}

static void read_materials(const cgltf_data *data, model_scene_t *scene) {
    cgltf_size i;
    for (i = 0; i < data->materials_count; i++) {
        const cgltf_material *src = &data->materials[i];
        int index = model_scene_add_material(scene, src->name != NULL ? src->name : "material");
        model_material_t *m;
        if (index < 0) continue;
        m = &scene->materials[index];
        if (src->has_pbr_metallic_roughness) {
            const cgltf_pbr_metallic_roughness *p = &src->pbr_metallic_roughness;
            memcpy(m->base_color, p->base_color_factor, sizeof(float) * 4);
            m->metallic = p->metallic_factor;
            m->roughness = p->roughness_factor;
            slot_texture(data, &p->base_color_texture, &m->slots[MODEL_SLOT_BASE]);
            slot_texture(data, &p->metallic_roughness_texture, &m->slots[MODEL_SLOT_METAL_ROUGH]);
        }
        slot_texture(data, &src->normal_texture, &m->slots[MODEL_SLOT_NORMAL]);
        slot_texture(data, &src->occlusion_texture, &m->slots[MODEL_SLOT_OCCLUSION]);
        slot_texture(data, &src->emissive_texture, &m->slots[MODEL_SLOT_EMISSIVE]);
        memcpy(m->emissive, src->emissive_factor, sizeof(float) * 3);
        m->double_sided = src->double_sided;
        m->alpha_cutoff = src->alpha_cutoff;
        m->alpha_mode = src->alpha_mode == cgltf_alpha_mode_mask ? MODEL_ALPHA_MASK : (src->alpha_mode == cgltf_alpha_mode_blend ? MODEL_ALPHA_BLEND : MODEL_ALPHA_OPAQUE);
    }
}

static float *unpack(const cgltf_accessor *accessor, int components) {
    cgltf_size count = accessor->count * (cgltf_size)components;
    float *out = (float *)malloc(sizeof(float) * (count > 0 ? count : 1));
    if (out == NULL) return NULL;
    if (cgltf_accessor_unpack_floats(accessor, out, count) == 0 && count > 0) {
        free(out);
        return NULL;
    }
    return out;
}

static float *unpack_color(const cgltf_accessor *accessor) {
    float *out = (float *)malloc(sizeof(float) * 4 * (accessor->count > 0 ? accessor->count : 1));
    cgltf_size i;
    if (out == NULL) return NULL;
    for (i = 0; i < accessor->count; i++) {
        out[i * 4 + 3] = 1.0f;
        cgltf_accessor_read_float(accessor, i, out + i * 4, accessor->type == cgltf_type_vec3 ? 3 : 4);
    }
    return out;
}

static int read_primitive(const cgltf_data *data, const cgltf_primitive *src, model_mesh_t *mesh, model_report_t *report) {
    const cgltf_accessor *position = NULL, *normal = NULL, *tangent = NULL, *uv0 = NULL, *uv1 = NULL, *color = NULL, *joints = NULL, *weights = NULL;
    model_primitive_t *p;
    cgltf_size a, i, count;
    unsigned int *raw;
    if (src->type != cgltf_primitive_type_triangles && src->type != cgltf_primitive_type_triangle_strip && src->type != cgltf_primitive_type_triangle_fan) {
        model_report_add(report, "A mesh part made of lines or points was skipped");
        return 0;
    }
    for (a = 0; a < src->attributes_count; a++) {
        const cgltf_attribute *attribute = &src->attributes[a];
        if (attribute->type == cgltf_attribute_type_position) position = attribute->data;
        else if (attribute->type == cgltf_attribute_type_normal) normal = attribute->data;
        else if (attribute->type == cgltf_attribute_type_tangent) tangent = attribute->data;
        else if (attribute->type == cgltf_attribute_type_texcoord && attribute->index == 0) uv0 = attribute->data;
        else if (attribute->type == cgltf_attribute_type_texcoord && attribute->index == 1) uv1 = attribute->data;
        else if (attribute->type == cgltf_attribute_type_color && attribute->index == 0) color = attribute->data;
        else if (attribute->type == cgltf_attribute_type_joints && attribute->index == 0) joints = attribute->data;
        else if (attribute->type == cgltf_attribute_type_weights && attribute->index == 0) weights = attribute->data;
    }
    if (position == NULL) return 0;
    p = model_scene_add_primitive(mesh);
    if (p == NULL) return 0;
    p->material = src->material != NULL ? (int)(src->material - data->materials) : -1;
    p->vertex_count = (int)position->count;
    p->position = unpack(position, 3);
    if (normal != NULL) p->normal = unpack(normal, 3);
    if (tangent != NULL) p->tangent = unpack(tangent, 4);
    if (uv0 != NULL) p->uv0 = unpack(uv0, 2);
    if (uv1 != NULL) p->uv1 = unpack(uv1, 2);
    if (color != NULL) p->color = unpack_color(color);
    if (joints != NULL && weights != NULL) {
        p->joints = (unsigned short *)malloc(sizeof(unsigned short) * 4 * (joints->count > 0 ? joints->count : 1));
        p->weights = unpack(weights, 4);
        if (p->joints != NULL)
            for (i = 0; i < joints->count; i++) {
                cgltf_uint j[4] = { 0, 0, 0, 0 };
                int k;
                cgltf_accessor_read_uint(joints, i, j, 4);
                for (k = 0; k < 4; k++) p->joints[i * 4 + k] = (unsigned short)j[k];
            }
    }
    count = src->indices != NULL ? src->indices->count : position->count;
    raw = (unsigned int *)malloc(sizeof(unsigned int) * (count > 0 ? count : 1));
    if (raw == NULL) return 0;
    for (i = 0; i < count; i++) raw[i] = src->indices != NULL ? (unsigned int)cgltf_accessor_read_index(src->indices, i) : (unsigned int)i;
    if (src->type == cgltf_primitive_type_triangles) {
        p->indices = raw;
        p->index_count = (int)(count / 3 * 3);
    } else {
        cgltf_size triangles = count >= 3 ? count - 2 : 0;
        p->indices = (unsigned int *)malloc(sizeof(unsigned int) * (triangles * 3 + 1));
        if (p->indices != NULL) {
            for (i = 0; i < triangles; i++) {
                if (src->type == cgltf_primitive_type_triangle_strip) {
                    p->indices[i * 3] = raw[i + (i & 1)];
                    p->indices[i * 3 + 1] = raw[i + 1 - (i & 1)];
                    p->indices[i * 3 + 2] = raw[i + 2];
                } else {
                    p->indices[i * 3] = raw[0];
                    p->indices[i * 3 + 1] = raw[i + 1];
                    p->indices[i * 3 + 2] = raw[i + 2];
                }
            }
            p->index_count = (int)(triangles * 3);
        }
        free(raw);
    }
    return 1;
}

static void quaternion_from_matrix(const float m[16], const float scale[3], float q[4]) {
    float r[9], trace;
    int i;
    for (i = 0; i < 3; i++) {
        r[i * 3] = m[i * 4] / (scale[i] != 0.0f ? scale[i] : 1.0f);
        r[i * 3 + 1] = m[i * 4 + 1] / (scale[i] != 0.0f ? scale[i] : 1.0f);
        r[i * 3 + 2] = m[i * 4 + 2] / (scale[i] != 0.0f ? scale[i] : 1.0f);
    }
    trace = r[0] + r[4] + r[8];
    if (trace > 0.0f) {
        float s = sqrtf(trace + 1.0f) * 2.0f;
        q[3] = 0.25f * s;
        q[0] = (r[5] - r[7]) / s;
        q[1] = (r[6] - r[2]) / s;
        q[2] = (r[1] - r[3]) / s;
    } else if (r[0] > r[4] && r[0] > r[8]) {
        float s = sqrtf(1.0f + r[0] - r[4] - r[8]) * 2.0f;
        q[3] = (r[5] - r[7]) / s;
        q[0] = 0.25f * s;
        q[1] = (r[1] + r[3]) / s;
        q[2] = (r[6] + r[2]) / s;
    } else if (r[4] > r[8]) {
        float s = sqrtf(1.0f + r[4] - r[0] - r[8]) * 2.0f;
        q[3] = (r[6] - r[2]) / s;
        q[0] = (r[1] + r[3]) / s;
        q[1] = 0.25f * s;
        q[2] = (r[5] + r[7]) / s;
    } else {
        float s = sqrtf(1.0f + r[8] - r[0] - r[4]) * 2.0f;
        q[3] = (r[1] - r[3]) / s;
        q[0] = (r[6] + r[2]) / s;
        q[1] = (r[5] + r[7]) / s;
        q[2] = 0.25f * s;
    }
}

static void read_node_transform(const cgltf_node *src, model_node_t *node) {
    if (src->has_matrix) {
        const float *m = src->matrix;
        int i;
        for (i = 0; i < 3; i++) {
            node->scale[i] = sqrtf(m[i * 4] * m[i * 4] + m[i * 4 + 1] * m[i * 4 + 1] + m[i * 4 + 2] * m[i * 4 + 2]);
            node->translation[i] = m[12 + i];
        }
        quaternion_from_matrix(m, node->scale, node->rotation);
        return;
    }
    if (src->has_translation) memcpy(node->translation, src->translation, sizeof(float) * 3);
    if (src->has_rotation) memcpy(node->rotation, src->rotation, sizeof(float) * 4);
    if (src->has_scale) memcpy(node->scale, src->scale, sizeof(float) * 3);
}

static void read_animations(const cgltf_data *data, model_scene_t *scene, model_report_t *report) {
    cgltf_size i, c;
    for (i = 0; i < data->animations_count; i++) {
        const cgltf_animation *src = &data->animations[i];
        model_animation_t *animation = (model_animation_t *)model_scene_grow((void **)&scene->animations, &scene->animation_count, sizeof(model_animation_t));
        if (animation == NULL) return;
        snprintf(animation->name, sizeof(animation->name), "%s", src->name != NULL ? src->name : "animation");
        for (c = 0; c < src->channels_count; c++) {
            const cgltf_animation_channel *channel = &src->channels[c];
            const cgltf_animation_sampler *sampler = channel->sampler;
            model_channel_t *out;
            int components, stride, k;
            float *times, *values;
            if (channel->target_node == NULL || sampler == NULL) continue;
            if (channel->target_path == cgltf_animation_path_type_weights) {
                model_report_add(report, "Shape key animation in '%s' was skipped", animation->name);
                continue;
            }
            if (channel->target_path != cgltf_animation_path_type_translation && channel->target_path != cgltf_animation_path_type_rotation &&
                channel->target_path != cgltf_animation_path_type_scale) continue;
            components = channel->target_path == cgltf_animation_path_type_rotation ? 4 : 3;
            stride = sampler->interpolation == cgltf_interpolation_type_cubic_spline ? 3 : 1;
            times = unpack(sampler->input, 1);
            values = unpack(sampler->output, components);
            if (times == NULL || values == NULL) { free(times); free(values); continue; }
            out = (model_channel_t *)model_scene_grow((void **)&animation->channels, &animation->channel_count, sizeof(model_channel_t));
            if (out == NULL) { free(times); free(values); return; }
            out->node = (int)(channel->target_node - data->nodes);
            out->path = channel->target_path == cgltf_animation_path_type_translation ? MODEL_PATH_TRANSLATION :
                        (channel->target_path == cgltf_animation_path_type_rotation ? MODEL_PATH_ROTATION : MODEL_PATH_SCALE);
            out->interpolation = sampler->interpolation == cgltf_interpolation_type_step ? MODEL_INTERP_STEP : MODEL_INTERP_LINEAR;
            out->key_count = (int)sampler->input->count;
            out->times = times;
            if (stride == 1) {
                out->values = values;
            } else {
                out->values = (float *)malloc(sizeof(float) * (size_t)components * (size_t)out->key_count);
                if (out->values != NULL)
                    for (k = 0; k < out->key_count; k++) memcpy(out->values + k * components, values + (k * 3 + 1) * components, sizeof(float) * (size_t)components);
                free(values);
                model_report_add(report, "Smooth curves in '%s' were converted to straight lines", animation->name);
            }
            if (out->key_count > 0 && times[out->key_count - 1] > animation->duration) animation->duration = times[out->key_count - 1];
        }
    }
}

model_scene_t *model_read_gltf(const char *path, model_report_t *report) {
    cgltf_options options;
    cgltf_data *data = NULL;
    model_scene_t *scene;
    cgltf_size i, k;
    const char *slash;
    memset(&options, 0, sizeof(options));
    if (cgltf_parse_file(&options, path, &data) != cgltf_result_success) return NULL;
    if (cgltf_load_buffers(&options, data, path) != cgltf_result_success) {
        cgltf_free(data);
        return NULL;
    }
    scene = model_scene_create();
    if (scene == NULL) {
        cgltf_free(data);
        return NULL;
    }
    slash = strrchr(path, '/');
    if (slash == NULL) slash = strrchr(path, '\\');
    snprintf(scene->source_name, sizeof(scene->source_name), "%s", slash != NULL ? slash + 1 : path);
    {
        char *dot = strrchr(scene->source_name, '.');
        if (dot != NULL) *dot = '\0';
    }
    read_images(data, scene, report);
    read_materials(data, scene);
    for (i = 0; i < data->meshes_count; i++) {
        int index = model_scene_add_mesh(scene, data->meshes[i].name != NULL ? data->meshes[i].name : "mesh");
        for (k = 0; k < data->meshes[i].primitives_count && index >= 0; k++) read_primitive(data, &data->meshes[i].primitives[k], &scene->meshes[index], report);
    }
    for (i = 0; i < data->lights_count; i++) {
        const cgltf_light *src = &data->lights[i];
        model_light_t *light = (model_light_t *)model_scene_grow((void **)&scene->lights, &scene->light_count, sizeof(model_light_t));
        if (light == NULL) break;
        snprintf(light->name, sizeof(light->name), "%s", src->name != NULL ? src->name : "light");
        light->type = src->type == cgltf_light_type_directional ? MODEL_LIGHT_DIRECTIONAL : (src->type == cgltf_light_type_spot ? MODEL_LIGHT_SPOT : MODEL_LIGHT_POINT);
        memcpy(light->color, src->color, sizeof(float) * 3);
        light->intensity = src->intensity;
        light->range = src->range;
        light->inner_angle = src->spot_inner_cone_angle;
        light->outer_angle = src->spot_outer_cone_angle;
    }
    for (i = 0; i < data->nodes_count; i++) {
        const cgltf_node *src = &data->nodes[i];
        int index = model_scene_add_node(scene, src->name != NULL ? src->name : "node", src->parent != NULL ? (int)(src->parent - data->nodes) : -1);
        if (index < 0) break;
        read_node_transform(src, &scene->nodes[index]);
        if (src->mesh != NULL) scene->nodes[index].mesh = (int)(src->mesh - data->meshes);
        if (src->skin != NULL) scene->nodes[index].skin = (int)(src->skin - data->skins);
        if (src->light != NULL) scene->nodes[index].light = (int)(src->light - data->lights);
        if (src->camera != NULL) model_report_add(report, "Camera '%s' is not stored in the model", src->camera->name != NULL ? src->camera->name : "camera");
    }
    for (i = 0; i < data->skins_count; i++) {
        const cgltf_skin *src = &data->skins[i];
        model_skin_t *skin = (model_skin_t *)model_scene_grow((void **)&scene->skins, &scene->skin_count, sizeof(model_skin_t));
        if (skin == NULL) break;
        snprintf(skin->name, sizeof(skin->name), "%s", src->name != NULL ? src->name : "skin");
        skin->joint_count = (int)src->joints_count;
        skin->joint_nodes = (int *)malloc(sizeof(int) * (src->joints_count > 0 ? src->joints_count : 1));
        skin->inverse_bind = (float *)malloc(sizeof(float) * 16 * (src->joints_count > 0 ? src->joints_count : 1));
        if (skin->joint_nodes == NULL || skin->inverse_bind == NULL) break;
        for (k = 0; k < src->joints_count; k++) {
            skin->joint_nodes[k] = (int)(src->joints[k] - data->nodes);
            if (src->inverse_bind_matrices != NULL) cgltf_accessor_read_float(src->inverse_bind_matrices, k, skin->inverse_bind + k * 16, 16);
            else {
                memset(skin->inverse_bind + k * 16, 0, sizeof(float) * 16);
                skin->inverse_bind[k * 16] = skin->inverse_bind[k * 16 + 5] = skin->inverse_bind[k * 16 + 10] = skin->inverse_bind[k * 16 + 15] = 1.0f;
            }
        }
    }
    read_animations(data, scene, report);
    cgltf_free(data);
    return scene;
}
