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

#include "ufbx_write/ufbx_write.h"

#include "formats/model/model_write.h"

#define KEY_SECOND ((double)UFBXW_KTIME_SECOND)

typedef struct {
    int *joints;
    ufbxw_real *weights;
    int count;
    int capacity;
} cluster_data_t;

static ufbxw_vec3 vec3(float x, float y, float z) {
    ufbxw_vec3 v;
    v.x = x;
    v.y = y;
    v.z = z;
    return v;
}

static ufbxw_matrix matrix_from_model(const float *m) {
    ufbxw_matrix out;
    int i;
    for (i = 0; i < 16; i++) out.m[i] = m[i];
    return out;
}

static int invert_affine(const float *m, float *out) {
    float a = m[0], b = m[4], c = m[8], d = m[1], e = m[5], f = m[9], g = m[2], h = m[6], i = m[10];
    float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    float inv;
    if (fabsf(det) < 1e-20f) return 0;
    inv = 1.0f / det;
    out[0] = (e * i - f * h) * inv;
    out[4] = -(b * i - c * h) * inv;
    out[8] = (b * f - c * e) * inv;
    out[1] = -(d * i - f * g) * inv;
    out[5] = (a * i - c * g) * inv;
    out[9] = -(a * f - c * d) * inv;
    out[2] = (d * h - e * g) * inv;
    out[6] = -(a * h - b * g) * inv;
    out[10] = (a * e - b * d) * inv;
    out[3] = out[7] = out[11] = 0.0f;
    out[12] = -(out[0] * m[12] + out[4] * m[13] + out[8] * m[14]);
    out[13] = -(out[1] * m[12] + out[5] * m[13] + out[9] * m[14]);
    out[14] = -(out[2] * m[12] + out[6] * m[13] + out[10] * m[14]);
    out[15] = 1.0f;
    return 1;
}

static void build_images(ufbxw_scene *fbx, const model_scene_t *scene, ufbxw_video *videos) {
    int i;
    for (i = 0; i < scene->image_count; i++) {
        const model_image_t *image = &scene->images[i];
        videos[i].id = 0;
        if (image->data != NULL && image->size > 0) {
            ufbxw_video video = ufbxw_create_video(fbx);
            ufbxw_set_name(fbx, video.id, image->name);
            ufbxw_video_set_filename(fbx, video, image->name);
            ufbxw_video_set_relative_filename(fbx, video, image->name);
            ufbxw_video_set_content(fbx, video, ufbxw_copy_byte_array(fbx, image->data, image->size));
            videos[i] = video;
        }
    }
}

static ufbxw_texture make_texture(ufbxw_scene *fbx, const model_scene_t *scene, const ufbxw_video *videos, const model_texture_t *slot, const char *label) {
    const model_image_t *image = &scene->images[slot->image];
    ufbxw_texture texture = ufbxw_create_texture(fbx, UFBXW_TEXTURE_FILE);
    const char *path = image->path[0] != '\0' ? image->path : image->name;
    ufbxw_set_name(fbx, texture.id, label);
    ufbxw_texture_set_filename(fbx, texture, path);
    ufbxw_texture_set_relative_filename(fbx, texture, path);
    if (videos[slot->image].id != 0) ufbxw_texture_set_video(fbx, texture, videos[slot->image]);
    if (slot->offset[0] != 0.0f || slot->offset[1] != 0.0f) ufbxw_set_vec3(fbx, texture.id, "Translation", vec3(slot->offset[0], -slot->offset[1], 0.0f));
    if (slot->scale[0] != 1.0f || slot->scale[1] != 1.0f) ufbxw_set_vec3(fbx, texture.id, "Scaling", vec3(slot->scale[0], slot->scale[1], 1.0f));
    if (slot->rotation != 0.0f) ufbxw_set_vec3(fbx, texture.id, "Rotation", vec3(0.0f, 0.0f, -slot->rotation * 57.2957795f));
    if (!slot->repeat_u) ufbxw_set_int(fbx, texture.id, "WrapModeU", 1);
    if (!slot->repeat_v) ufbxw_set_int(fbx, texture.id, "WrapModeV", 1);
    return texture;
}

static void attach_slot(ufbxw_scene *fbx, const model_scene_t *scene, const ufbxw_video *videos, ufbxw_material material, const model_material_t *src, int slot, const char *property, const char *label) {
    char name[160];
    ufbxw_texture texture;
    if (src->slots[slot].image < 0 || src->slots[slot].image >= scene->image_count) return;
    snprintf(name, sizeof(name), "%s_%s", src->name, label);
    texture = make_texture(fbx, scene, videos, &src->slots[slot], name);
    ufbxw_material_set_texture(fbx, material, property, texture);
}

static void build_materials(ufbxw_scene *fbx, const model_scene_t *scene, const ufbxw_video *videos, ufbxw_material *materials) {
    int i;
    for (i = 0; i < scene->material_count; i++) {
        const model_material_t *src = &scene->materials[i];
        ufbxw_material material = ufbxw_create_material(fbx, UFBXW_MATERIAL_FBX_PHONG);
        ufbxw_set_name(fbx, material.id, src->name);
        ufbxw_set_vec3(fbx, material.id, "DiffuseColor", vec3(src->base_color[0], src->base_color[1], src->base_color[2]));
        ufbxw_set_vec3(fbx, material.id, "EmissiveColor", vec3(src->emissive[0], src->emissive[1], src->emissive[2]));
        ufbxw_set_real(fbx, material.id, "TransparencyFactor", 1.0 - src->base_color[3]);
        ufbxw_add_real(fbx, material.id, "Rebax_Metallic", UFBXW_PROP_TYPE_NUMBER, src->metallic);
        ufbxw_add_real(fbx, material.id, "Rebax_Roughness", UFBXW_PROP_TYPE_NUMBER, src->roughness);
        ufbxw_add_real(fbx, material.id, "Rebax_AlphaCutoff", UFBXW_PROP_TYPE_NUMBER, src->alpha_cutoff);
        ufbxw_add_int(fbx, material.id, "Rebax_AlphaMode", UFBXW_PROP_TYPE_INT, src->alpha_mode);
        ufbxw_add_int(fbx, material.id, "Rebax_DoubleSided", UFBXW_PROP_TYPE_INT, src->double_sided);
        attach_slot(fbx, scene, videos, material, src, MODEL_SLOT_BASE, "DiffuseColor", "base");
        attach_slot(fbx, scene, videos, material, src, MODEL_SLOT_NORMAL, "NormalMap", "normal");
        attach_slot(fbx, scene, videos, material, src, MODEL_SLOT_EMISSIVE, "EmissiveColor", "emissive");
        attach_slot(fbx, scene, videos, material, src, MODEL_SLOT_METAL_ROUGH, "Rebax_MetalRoughMap", "metal_rough");
        attach_slot(fbx, scene, videos, material, src, MODEL_SLOT_OCCLUSION, "Rebax_OcclusionMap", "occlusion");
        materials[i] = material;
    }
}

static int slot_of(const int *slots, int count, int material) {
    int i;
    for (i = 0; i < count; i++)
        if (slots[i] == material) return i;
    return -1;
}

static void add_cluster_weight(cluster_data_t *clusters, int joint, int vertex, float weight) {
    cluster_data_t *c = &clusters[joint];
    if (c->count == c->capacity) {
        int capacity = c->capacity == 0 ? 64 : c->capacity * 2;
        int *indices = (int *)realloc(c->joints, sizeof(int) * (size_t)capacity);
        ufbxw_real *weights;
        if (indices == NULL) return;
        c->joints = indices;
        weights = (ufbxw_real *)realloc(c->weights, sizeof(ufbxw_real) * (size_t)capacity);
        if (weights == NULL) return;
        c->weights = weights;
        c->capacity = capacity;
    }
    c->joints[c->count] = vertex;
    c->weights[c->count] = weight;
    c->count++;
}

static void build_mesh(ufbxw_scene *fbx, const model_scene_t *scene, int mesh_index, const ufbxw_node *nodes, const ufbxw_material *materials, int *used_slots, int *slot_count, ufbxw_mesh *out_mesh, int *skin_of_mesh) {
    const model_mesh_t *mesh = &scene->meshes[mesh_index];
    int total_vertices = 0, total_indices = 0, p, i, n, any_normal = 0, any_uv = 0, any_color = 0, any_skin = 0;
    ufbxw_vec3 *positions, *normals = NULL;
    ufbxw_vec2 *uvs = NULL;
    ufbxw_vec4 *colors = NULL;
    int32_t *indices, *face_materials;
    int base = 0, write = 0;
    ufbxw_mesh fbx_mesh;
    *slot_count = 0;
    *skin_of_mesh = -1;
    for (p = 0; p < mesh->primitive_count; p++) {
        const model_primitive_t *prim = &mesh->primitives[p];
        total_vertices += prim->vertex_count;
        total_indices += prim->index_count / 3 * 3;
        if (prim->normal != NULL) any_normal = 1;
        if (prim->uv0 != NULL) any_uv = 1;
        if (prim->color != NULL) any_color = 1;
        if (prim->joints != NULL && prim->weights != NULL) any_skin = 1;
        if (slot_of(used_slots, *slot_count, prim->material) < 0 && *slot_count < 64) used_slots[(*slot_count)++] = prim->material;
    }
    fbx_mesh = ufbxw_create_mesh(fbx);
    ufbxw_set_name(fbx, fbx_mesh.id, mesh->name);
    positions = (ufbxw_vec3 *)malloc(sizeof(ufbxw_vec3) * (size_t)(total_vertices > 0 ? total_vertices : 1));
    indices = (int32_t *)malloc(sizeof(int32_t) * (size_t)(total_indices > 0 ? total_indices : 1));
    face_materials = (int32_t *)malloc(sizeof(int32_t) * (size_t)(total_indices / 3 > 0 ? total_indices / 3 : 1));
    if (any_normal) normals = (ufbxw_vec3 *)calloc((size_t)(total_vertices > 0 ? total_vertices : 1), sizeof(ufbxw_vec3));
    if (any_uv) uvs = (ufbxw_vec2 *)calloc((size_t)(total_vertices > 0 ? total_vertices : 1), sizeof(ufbxw_vec2));
    if (any_color) colors = (ufbxw_vec4 *)calloc((size_t)(total_vertices > 0 ? total_vertices : 1), sizeof(ufbxw_vec4));
    if (positions == NULL || indices == NULL || face_materials == NULL) {
        free(positions); free(indices); free(face_materials); free(normals); free(uvs); free(colors);
        out_mesh->id = 0;
        return;
    }
    for (p = 0; p < mesh->primitive_count; p++) {
        const model_primitive_t *prim = &mesh->primitives[p];
        int slot = slot_of(used_slots, *slot_count, prim->material);
        for (i = 0; i < prim->vertex_count; i++) {
            positions[base + i] = vec3(prim->position[i * 3], prim->position[i * 3 + 1], prim->position[i * 3 + 2]);
            if (normals != NULL) normals[base + i] = prim->normal != NULL ? vec3(prim->normal[i * 3], prim->normal[i * 3 + 1], prim->normal[i * 3 + 2]) : vec3(0.0f, 1.0f, 0.0f);
            if (uvs != NULL && prim->uv0 != NULL) {
                uvs[base + i].x = prim->uv0[i * 2];
                uvs[base + i].y = 1.0 - prim->uv0[i * 2 + 1];
            }
            if (colors != NULL) {
                ufbxw_vec4 c;
                c.x = prim->color != NULL ? prim->color[i * 4] : 1.0;
                c.y = prim->color != NULL ? prim->color[i * 4 + 1] : 1.0;
                c.z = prim->color != NULL ? prim->color[i * 4 + 2] : 1.0;
                c.w = prim->color != NULL ? prim->color[i * 4 + 3] : 1.0;
                colors[base + i] = c;
            }
        }
        for (i = 0; i + 2 < prim->index_count; i += 3) {
            indices[write * 3] = (int32_t)(base + (int)prim->indices[i]);
            indices[write * 3 + 1] = (int32_t)(base + (int)prim->indices[i + 1]);
            indices[write * 3 + 2] = (int32_t)(base + (int)prim->indices[i + 2]);
            face_materials[write] = slot < 0 ? 0 : slot;
            write++;
        }
        base += prim->vertex_count;
    }
    ufbxw_mesh_set_vertices(fbx, fbx_mesh, ufbxw_copy_vec3_array(fbx, positions, (size_t)total_vertices));
    ufbxw_mesh_set_triangles(fbx, fbx_mesh, ufbxw_copy_int_array(fbx, indices, (size_t)total_indices));
    if (normals != NULL) ufbxw_mesh_set_normals(fbx, fbx_mesh, ufbxw_copy_vec3_array(fbx, normals, (size_t)total_vertices), UFBXW_ATTRIBUTE_MAPPING_VERTEX);
    if (uvs != NULL) ufbxw_mesh_set_uvs(fbx, fbx_mesh, 0, ufbxw_copy_vec2_array(fbx, uvs, (size_t)total_vertices), UFBXW_ATTRIBUTE_MAPPING_VERTEX);
    if (colors != NULL) ufbxw_mesh_set_colors(fbx, fbx_mesh, 0, ufbxw_copy_vec4_array(fbx, colors, (size_t)total_vertices), UFBXW_ATTRIBUTE_MAPPING_VERTEX);
    if (*slot_count > 1) ufbxw_mesh_set_face_material(fbx, fbx_mesh, ufbxw_copy_int_array(fbx, face_materials, (size_t)(total_indices / 3)));
    else ufbxw_mesh_set_single_material(fbx, fbx_mesh, 0);
    for (n = 0; n < scene->node_count; n++)
        if (scene->nodes[n].mesh == mesh_index) {
            ufbxw_mesh_add_instance(fbx, fbx_mesh, nodes[n]);
            for (i = 0; i < *slot_count; i++)
                if (used_slots[i] >= 0 && used_slots[i] < scene->material_count) ufbxw_node_set_material(fbx, nodes[n], (size_t)i, materials[used_slots[i]]);
            if (any_skin && *skin_of_mesh < 0 && scene->nodes[n].skin >= 0) *skin_of_mesh = scene->nodes[n].skin;
        }
    *out_mesh = fbx_mesh;
    free(positions); free(indices); free(face_materials); free(normals); free(uvs); free(colors);
}

static void build_skin(ufbxw_scene *fbx, const model_scene_t *scene, int mesh_index, int skin_index, ufbxw_mesh fbx_mesh, const ufbxw_node *nodes) {
    const model_mesh_t *mesh = &scene->meshes[mesh_index];
    const model_skin_t *skin = &scene->skins[skin_index];
    cluster_data_t *clusters = (cluster_data_t *)calloc((size_t)(skin->joint_count > 0 ? skin->joint_count : 1), sizeof(cluster_data_t));
    ufbxw_skin_deformer deformer;
    int p, i, k, j, base = 0;
    if (clusters == NULL) return;
    for (p = 0; p < mesh->primitive_count; p++) {
        const model_primitive_t *prim = &mesh->primitives[p];
        if (prim->joints != NULL && prim->weights != NULL)
            for (i = 0; i < prim->vertex_count; i++)
                for (k = 0; k < 4; k++) {
                    int joint = prim->joints[i * 4 + k];
                    float weight = prim->weights[i * 4 + k];
                    if (weight > 0.0f && joint < skin->joint_count) add_cluster_weight(clusters, joint, base + i, weight);
                }
        base += prim->vertex_count;
    }
    deformer = ufbxw_create_skin_deformer(fbx, fbx_mesh);
    for (j = 0; j < skin->joint_count; j++) {
        int node = skin->joint_nodes[j];
        ufbxw_skin_cluster cluster;
        float inverse[16];
        if (node < 0 || node >= scene->node_count) continue;
        cluster = ufbxw_create_skin_cluster(fbx, deformer, nodes[node]);
        if (clusters[j].count > 0)
            ufbxw_skin_cluster_set_weights(fbx, cluster, ufbxw_copy_int_array(fbx, clusters[j].joints, (size_t)clusters[j].count), ufbxw_copy_real_array(fbx, clusters[j].weights, (size_t)clusters[j].count));
        ufbxw_skin_cluster_set_transform(fbx, cluster, matrix_from_model(skin->inverse_bind + j * 16));
        if (invert_affine(skin->inverse_bind + j * 16, inverse)) ufbxw_skin_cluster_set_link_transform(fbx, cluster, matrix_from_model(inverse));
    }
    for (j = 0; j < skin->joint_count; j++) {
        free(clusters[j].joints);
        free(clusters[j].weights);
    }
    free(clusters);
}

static void build_lights(ufbxw_scene *fbx, const model_scene_t *scene, const ufbxw_node *nodes) {
    int n;
    for (n = 0; n < scene->node_count; n++) {
        int index = scene->nodes[n].light;
        const model_light_t *src;
        ufbxw_light light;
        if (index < 0 || index >= scene->light_count) continue;
        src = &scene->lights[index];
        light = ufbxw_create_light(fbx, nodes[n]);
        ufbxw_set_name(fbx, light.id, src->name);
        ufbxw_light_set_type(fbx, light, src->type == MODEL_LIGHT_DIRECTIONAL ? UFBXW_LIGHT_DIRECTIONAL : (src->type == MODEL_LIGHT_SPOT ? UFBXW_LIGHT_SPOT : UFBXW_LIGHT_POINT));
        ufbxw_light_set_color(fbx, light, vec3(src->color[0], src->color[1], src->color[2]));
        ufbxw_light_set_intensity(fbx, light, src->intensity * 100.0f);
        ufbxw_light_set_inner_angle(fbx, light, src->inner_angle * 57.2957795f);
        ufbxw_light_set_outer_angle(fbx, light, src->outer_angle * 57.2957795f);
    }
}

static void unwrap_euler(ufbxw_vec3 *current, const ufbxw_vec3 *previous) {
    double *c = &current->x;
    const double *p = &previous->x;
    int k;
    for (k = 0; k < 3; k++) {
        while (c[k] - p[k] > 180.0) c[k] -= 360.0;
        while (c[k] - p[k] < -180.0) c[k] += 360.0;
    }
}

static void build_animations(ufbxw_scene *fbx, const model_scene_t *scene, const ufbxw_node *nodes) {
    int a, c, k;
    for (a = 0; a < scene->animation_count; a++) {
        const model_animation_t *src = &scene->animations[a];
        ufbxw_anim_stack stack = a == 0 ? ufbxw_get_default_anim_stack(fbx) : ufbxw_create_anim_stack(fbx);
        ufbxw_anim_layer layer = a == 0 ? ufbxw_get_default_anim_layer(fbx) : ufbxw_create_anim_layer(fbx, stack);
        ufbxw_set_name(fbx, stack.id, src->name);
        ufbxw_anim_stack_set_time_range(fbx, stack, 0, (ufbxw_ktime)(src->duration * KEY_SECOND));
        ufbxw_anim_stack_set_reference_time_range(fbx, stack, 0, (ufbxw_ktime)(src->duration * KEY_SECOND));
        for (c = 0; c < src->channel_count; c++) {
            const model_channel_t *channel = &src->channels[c];
            ufbxw_anim_prop prop;
            ufbxw_vec3 previous = { 0, 0, 0 };
            uint32_t type = channel->interpolation == MODEL_INTERP_STEP ? UFBXW_KEYFRAME_CONSTANT : UFBXW_KEYFRAME_LINEAR;
            if (channel->node < 0 || channel->node >= scene->node_count || channel->key_count <= 0) continue;
            if (channel->path == MODEL_PATH_TRANSLATION) prop = ufbxw_node_animate_translation(fbx, nodes[channel->node], layer);
            else if (channel->path == MODEL_PATH_ROTATION) prop = ufbxw_node_animate_rotation(fbx, nodes[channel->node], layer);
            else prop = ufbxw_node_animate_scaling(fbx, nodes[channel->node], layer);
            for (k = 0; k < channel->key_count; k++) {
                ufbxw_ktime time = (ufbxw_ktime)((double)channel->times[k] * KEY_SECOND);
                ufbxw_vec3 value;
                if (channel->path == MODEL_PATH_ROTATION) {
                    ufbxw_quat q;
                    q.x = channel->values[k * 4]; q.y = channel->values[k * 4 + 1]; q.z = channel->values[k * 4 + 2]; q.w = channel->values[k * 4 + 3];
                    value = ufbxw_quat_to_euler(q, UFBXW_ROTATION_ORDER_XYZ);
                    if (k > 0) unwrap_euler(&value, &previous);
                    previous = value;
                } else {
                    value = vec3(channel->values[k * 3], channel->values[k * 3 + 1], channel->values[k * 3 + 2]);
                }
                ufbxw_anim_add_keyframe_vec3(fbx, prop, time, value, type);
            }
        }
    }
}

int model_write_fbx(const model_scene_t *scene, const char *path, model_report_t *report) {
    ufbxw_scene_opts scene_opts;
    ufbxw_scene *fbx;
    ufbxw_node *nodes;
    ufbxw_material *materials;
    ufbxw_video *videos;
    ufbxw_coordinate_axes axes;
    ufbxw_error error;
    ufbxw_save_info info;
    int i, ok;
    memset(&scene_opts, 0, sizeof(scene_opts));
    fbx = ufbxw_create_scene(&scene_opts);
    if (fbx == NULL) return 0;
    nodes = (ufbxw_node *)calloc((size_t)(scene->node_count > 0 ? scene->node_count : 1), sizeof(ufbxw_node));
    materials = (ufbxw_material *)calloc((size_t)(scene->material_count > 0 ? scene->material_count : 1), sizeof(ufbxw_material));
    videos = (ufbxw_video *)calloc((size_t)(scene->image_count > 0 ? scene->image_count : 1), sizeof(ufbxw_video));
    if (nodes == NULL || materials == NULL || videos == NULL) {
        free(nodes); free(materials); free(videos);
        ufbxw_free_scene(fbx);
        return 0;
    }
    axes.right = UFBXW_COORDINATE_AXIS_POSITIVE_X;
    axes.up = UFBXW_COORDINATE_AXIS_POSITIVE_Y;
    axes.front = UFBXW_COORDINATE_AXIS_POSITIVE_Z;
    ufbxw_scene_set_coordinate_axes(fbx, axes);
    ufbxw_scene_set_unit_scale_factor(fbx, 100.0);
    memset(&info, 0, sizeof(info));
    info.application_vendor = ufbxw_str("Rebax");
    info.application_name = ufbxw_str("Rebax Engine");
    ufbxw_set_save_info(fbx, &info);
    for (i = 0; i < scene->node_count; i++) {
        const model_node_t *src = &scene->nodes[i];
        ufbxw_quat q;
        nodes[i] = ufbxw_create_node(fbx);
        ufbxw_set_name(fbx, nodes[i].id, src->name);
        ufbxw_node_set_translation(fbx, nodes[i], vec3(src->translation[0], src->translation[1], src->translation[2]));
        q.x = src->rotation[0]; q.y = src->rotation[1]; q.z = src->rotation[2]; q.w = src->rotation[3];
        ufbxw_node_set_rotation_quat(fbx, nodes[i], q, UFBXW_ROTATION_ORDER_XYZ);
        ufbxw_node_set_scaling(fbx, nodes[i], vec3(src->scale[0], src->scale[1], src->scale[2]));
    }
    for (i = 0; i < scene->node_count; i++) {
        int parent = scene->nodes[i].parent;
        if (parent >= 0 && parent < scene->node_count && parent != i) ufbxw_node_set_parent(fbx, nodes[i], nodes[parent]);
    }
    build_images(fbx, scene, videos);
    build_materials(fbx, scene, videos, materials);
    for (i = 0; i < scene->mesh_count; i++) {
        int slots[64], slot_count = 0, skin = -1;
        ufbxw_mesh mesh;
        mesh.id = 0;
        build_mesh(fbx, scene, i, nodes, materials, slots, &slot_count, &mesh, &skin);
        if (mesh.id != 0 && skin >= 0 && skin < scene->skin_count) build_skin(fbx, scene, i, skin, mesh, nodes);
    }
    build_lights(fbx, scene, nodes);
    build_animations(fbx, scene, nodes);
    ufbxw_prepare_scene(fbx, &ufbxw_default_prepare_opts);
    memset(&error, 0, sizeof(error));
    ok = ufbxw_save_file(fbx, path, NULL, &error);
    if (!ok) model_report_add(report, "The FBX file could not be written: %s", error.description);
    if (scene->extra_count > 0) model_report_add(report, "Extra notes stored with the model were not saved in FBX");
    free(nodes);
    free(materials);
    free(videos);
    ufbxw_free_scene(fbx);
    return ok;
}
