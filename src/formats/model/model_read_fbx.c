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

#include "ufbx/ufbx.h"

#include "formats/model/model_read.h"

typedef struct {
    float position[3];
    float normal[3];
    float tangent[3];
    float uv0[2];
    float uv1[2];
    float color[4];
    float weights[4];
    unsigned short joints[4];
} fbx_vertex_t;

static void copy_matrix(const ufbx_matrix *m, float out[16]) {
    int c, r;
    for (c = 0; c < 4; c++) {
        for (r = 0; r < 3; r++) out[c * 4 + r] = (float)m->cols[c].v[r];
        out[c * 4 + 3] = c == 3 ? 1.0f : 0.0f;
    }
}

static const char *base_name(const ufbx_string *path) {
    const char *slash = NULL;
    size_t i;
    for (i = 0; i < path->length; i++)
        if (path->data[i] == '/' || path->data[i] == '\\') slash = path->data + i;
    return slash != NULL ? slash + 1 : path->data;
}

static void read_images(const ufbx_scene *src, model_scene_t *scene, int *map) {
    size_t i;
    for (i = 0; i < src->textures.count; i++) {
        const ufbx_texture *texture = src->textures.data[i];
        char name[MODEL_NAME_MAX], path[MODEL_PATH_MAX];
        int index;
        map[i] = -1;
        if (texture->type != UFBX_TEXTURE_FILE) continue;
        path[0] = '\0';
        if (texture->relative_filename.length > 0) {
            snprintf(path, sizeof(path), "%s", texture->relative_filename.data);
            { char *p; for (p = path; *p != '\0'; p++) if (*p == '\\') *p = '/'; }
        } else if (texture->filename.length > 0) {
            snprintf(path, sizeof(path), "%s", base_name(&texture->filename));
        }
        if (path[0] != '\0') {
            const char *slash = strrchr(path, '/');
            snprintf(name, sizeof(name), "%s", slash != NULL ? slash + 1 : path);
        } else {
            snprintf(name, sizeof(name), "texture_%d.png", (int)i);
        }
        {
            int existing;
            index = -1;
            for (existing = 0; existing < scene->image_count; existing++) {
                const model_image_t *other = &scene->images[existing];
                int same_data = texture->content.size > 0 ? (other->size == texture->content.size && other->data != NULL && memcmp(other->data, texture->content.data, other->size) == 0) : (other->data == NULL && strcmp(other->path, path) == 0);
                if (same_data && strcmp(other->name, name) == 0) { index = existing; break; }
            }
            if (index >= 0) { map[i] = index; continue; }
        }
        index = model_scene_add_image(scene, texture->content.size > 0 ? "" : path, name);
        if (index < 0) continue;
        if (texture->content.size > 0) {
            scene->images[index].data = (unsigned char *)malloc(texture->content.size);
            if (scene->images[index].data != NULL) {
                memcpy(scene->images[index].data, texture->content.data, texture->content.size);
                scene->images[index].size = texture->content.size;
            }
        }
        map[i] = index;
    }
}

static void set_slot(const ufbx_material_map *map, const int *image_map, model_texture_t *out) {
    const ufbx_texture *texture = map->texture;
    if (texture == NULL || !map->texture_enabled) return;
    out->image = image_map[texture->typed_id];
    out->repeat_u = texture->wrap_u == UFBX_WRAP_REPEAT;
    out->repeat_v = texture->wrap_v == UFBX_WRAP_REPEAT;
    if (texture->has_uv_transform) {
        const ufbx_transform *t = &texture->uv_transform;
        out->offset[0] = (float)t->translation.x;
        out->offset[1] = -(float)t->translation.y;
        out->scale[0] = (float)t->scale.x;
        out->scale[1] = (float)t->scale.y;
        out->rotation = -2.0f * atan2f((float)t->rotation.z, (float)t->rotation.w);
    }
}

static void read_materials(const ufbx_scene *src, model_scene_t *scene, const int *image_map) {
    size_t i;
    for (i = 0; i < src->materials.count; i++) {
        const ufbx_material *material = src->materials.data[i];
        int index = model_scene_add_material(scene, material->name.length > 0 ? material->name.data : "material");
        model_material_t *m;
        const ufbx_material_pbr_maps *pbr = &material->pbr;
        float factor = 1.0f;
        int custom = 0;
        if (index < 0) continue;
        m = &scene->materials[index];
        if (pbr->base_color.has_value) {
            m->base_color[0] = (float)pbr->base_color.value_vec4.x;
            m->base_color[1] = (float)pbr->base_color.value_vec4.y;
            m->base_color[2] = (float)pbr->base_color.value_vec4.z;
            if (pbr->base_color.value_components > 3) m->base_color[3] = (float)pbr->base_color.value_vec4.w;
        }
        if (pbr->base_factor.has_value) {
            m->base_color[0] *= (float)pbr->base_factor.value_real;
            m->base_color[1] *= (float)pbr->base_factor.value_real;
            m->base_color[2] *= (float)pbr->base_factor.value_real;
        }
        if (pbr->metalness.has_value) m->metallic = (float)pbr->metalness.value_real;
        if (pbr->roughness.has_value) m->roughness = (float)pbr->roughness.value_real;
        if (pbr->emission_color.has_value) {
            if (pbr->emission_factor.has_value) factor = (float)pbr->emission_factor.value_real;
            m->emissive[0] = (float)pbr->emission_color.value_vec4.x * factor;
            m->emissive[1] = (float)pbr->emission_color.value_vec4.y * factor;
            m->emissive[2] = (float)pbr->emission_color.value_vec4.z * factor;
        }
        if (pbr->opacity.has_value && pbr->opacity.value_real < 1.0) {
            m->base_color[3] *= (float)pbr->opacity.value_real;
            m->alpha_mode = MODEL_ALPHA_BLEND;
        }
        if (pbr->opacity.texture != NULL) m->alpha_mode = MODEL_ALPHA_BLEND;
        m->double_sided = material->features.double_sided.enabled;
        if (ufbx_find_prop(&material->props, "Rebax_Metallic") != NULL) {
            m->metallic = (float)ufbx_find_real(&material->props, "Rebax_Metallic", 0.0);
            m->roughness = (float)ufbx_find_real(&material->props, "Rebax_Roughness", 1.0);
            m->alpha_cutoff = (float)ufbx_find_real(&material->props, "Rebax_AlphaCutoff", 0.5);
            m->alpha_mode = (int)ufbx_find_int(&material->props, "Rebax_AlphaMode", 0);
            m->double_sided = (int)ufbx_find_int(&material->props, "Rebax_DoubleSided", 0);
            m->base_color[3] = 1.0f - (float)ufbx_find_real(&material->props, "TransparencyFactor", 0.0);
            custom = 1;
        }
        set_slot(&pbr->base_color, image_map, &m->slots[MODEL_SLOT_BASE]);
        set_slot(&pbr->normal_map, image_map, &m->slots[MODEL_SLOT_NORMAL]);
        set_slot(pbr->roughness.texture != NULL ? &pbr->roughness : &pbr->metalness, image_map, &m->slots[MODEL_SLOT_METAL_ROUGH]);
        set_slot(&pbr->ambient_occlusion, image_map, &m->slots[MODEL_SLOT_OCCLUSION]);
        set_slot(&pbr->emission_color, image_map, &m->slots[MODEL_SLOT_EMISSIVE]);
        if (custom) {
            ufbx_material_map extra;
            memset(&extra, 0, sizeof(extra));
            extra.texture_enabled = true;
            extra.texture = ufbx_find_prop_texture(material, "Rebax_MetalRoughMap");
            m->slots[MODEL_SLOT_METAL_ROUGH].image = -1;
            set_slot(&extra, image_map, &m->slots[MODEL_SLOT_METAL_ROUGH]);
            extra.texture = ufbx_find_prop_texture(material, "Rebax_OcclusionMap");
            m->slots[MODEL_SLOT_OCCLUSION].image = -1;
            set_slot(&extra, image_map, &m->slots[MODEL_SLOT_OCCLUSION]);
        }
    }
}

static void fill_skin(const ufbx_mesh *mesh, const ufbx_skin_deformer *skin, uint32_t corner, fbx_vertex_t *vertex, int *too_many) {
    uint32_t vertex_index = mesh->vertex_indices.data[corner];
    ufbx_skin_vertex info = skin->vertices.data[vertex_index];
    uint32_t count = info.num_weights < 4 ? info.num_weights : 4, k;
    float total = 0.0f;
    if (info.num_weights > 4) *too_many = 1;
    for (k = 0; k < count; k++) {
        ufbx_skin_weight weight = skin->weights.data[info.weight_begin + k];
        vertex->joints[k] = (unsigned short)weight.cluster_index;
        vertex->weights[k] = (float)weight.weight;
        total += vertex->weights[k];
    }
    if (total > 0.0f)
        for (k = 0; k < count; k++) vertex->weights[k] /= total;
}

static void read_part(const ufbx_mesh *mesh, const ufbx_mesh_part *part, const ufbx_material *material, model_mesh_t *out, int *too_many) {
    size_t corner_count = part->num_triangles * 3;
    uint32_t *corners, *indices;
    fbx_vertex_t *vertices;
    uint32_t *face_corners;
    size_t t = 0, f, unique;
    const ufbx_skin_deformer *skin = mesh->skin_deformers.count > 0 ? mesh->skin_deformers.data[0] : NULL;
    ufbx_vertex_stream stream;
    ufbx_error error;
    model_primitive_t *p;
    size_t i;
    if (corner_count == 0) return;
    corners = (uint32_t *)malloc(sizeof(uint32_t) * corner_count);
    indices = (uint32_t *)malloc(sizeof(uint32_t) * corner_count);
    vertices = (fbx_vertex_t *)calloc(corner_count, sizeof(fbx_vertex_t));
    face_corners = (uint32_t *)malloc(sizeof(uint32_t) * (mesh->max_face_triangles * 3 + 3));
    if (corners == NULL || indices == NULL || vertices == NULL || face_corners == NULL) goto done;
    for (f = 0; f < part->num_faces; f++) {
        ufbx_face face = mesh->faces.data[part->face_indices.data[f]];
        uint32_t triangles;
        if (face.num_indices < 3) continue;
        triangles = ufbx_triangulate_face(face_corners, mesh->max_face_triangles * 3, mesh, face);
        for (i = 0; i < (size_t)triangles * 3 && t < corner_count; i++) corners[t++] = face_corners[i];
    }
    corner_count = t;
    for (i = 0; i < corner_count; i++) {
        uint32_t c = corners[i];
        fbx_vertex_t *v = &vertices[i];
        ufbx_vec3 position = ufbx_get_vertex_vec3(&mesh->vertex_position, c);
        v->position[0] = (float)position.x; v->position[1] = (float)position.y; v->position[2] = (float)position.z;
        if (mesh->vertex_normal.exists) {
            ufbx_vec3 n = ufbx_get_vertex_vec3(&mesh->vertex_normal, c);
            v->normal[0] = (float)n.x; v->normal[1] = (float)n.y; v->normal[2] = (float)n.z;
        }
        if (mesh->vertex_tangent.exists) {
            ufbx_vec3 n = ufbx_get_vertex_vec3(&mesh->vertex_tangent, c);
            v->tangent[0] = (float)n.x; v->tangent[1] = (float)n.y; v->tangent[2] = (float)n.z;
        }
        if (mesh->vertex_uv.exists) {
            ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, c);
            v->uv0[0] = (float)uv.x; v->uv0[1] = 1.0f - (float)uv.y;
        }
        if (mesh->uv_sets.count > 1 && mesh->uv_sets.data[1].vertex_uv.exists) {
            ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh->uv_sets.data[1].vertex_uv, c);
            v->uv1[0] = (float)uv.x; v->uv1[1] = 1.0f - (float)uv.y;
        }
        if (mesh->vertex_color.exists) {
            ufbx_vec4 col = ufbx_get_vertex_vec4(&mesh->vertex_color, c);
            v->color[0] = (float)col.x; v->color[1] = (float)col.y; v->color[2] = (float)col.z; v->color[3] = (float)col.w;
        } else {
            v->color[0] = v->color[1] = v->color[2] = v->color[3] = 1.0f;
        }
        if (skin != NULL) fill_skin(mesh, skin, c, v, too_many);
    }
    stream.data = vertices;
    stream.vertex_count = corner_count;
    stream.vertex_size = sizeof(fbx_vertex_t);
    unique = ufbx_generate_indices(&stream, 1, indices, corner_count, NULL, &error);
    if (error.type != UFBX_ERROR_NONE) goto done;
    p = model_scene_add_primitive(out);
    if (p == NULL) goto done;
    p->material = material != NULL ? (int)material->typed_id : -1;
    p->vertex_count = (int)unique;
    p->index_count = (int)corner_count;
    p->indices = (unsigned int *)malloc(sizeof(unsigned int) * corner_count);
    p->position = (float *)malloc(sizeof(float) * 3 * unique);
    p->normal = mesh->vertex_normal.exists ? (float *)malloc(sizeof(float) * 3 * unique) : NULL;
    p->tangent = mesh->vertex_tangent.exists ? (float *)malloc(sizeof(float) * 4 * unique) : NULL;
    p->uv0 = mesh->vertex_uv.exists ? (float *)malloc(sizeof(float) * 2 * unique) : NULL;
    p->uv1 = mesh->uv_sets.count > 1 ? (float *)malloc(sizeof(float) * 2 * unique) : NULL;
    p->color = mesh->vertex_color.exists ? (float *)malloc(sizeof(float) * 4 * unique) : NULL;
    if (skin != NULL) {
        p->joints = (unsigned short *)malloc(sizeof(unsigned short) * 4 * unique);
        p->weights = (float *)malloc(sizeof(float) * 4 * unique);
    }
    if (p->indices == NULL || p->position == NULL) goto done;
    for (i = 0; i < corner_count; i++) p->indices[i] = indices[i];
    for (i = 0; i < unique; i++) {
        const fbx_vertex_t *v = &vertices[i];
        memcpy(p->position + i * 3, v->position, sizeof(float) * 3);
        if (p->normal != NULL) memcpy(p->normal + i * 3, v->normal, sizeof(float) * 3);
        if (p->tangent != NULL) {
            memcpy(p->tangent + i * 4, v->tangent, sizeof(float) * 3);
            p->tangent[i * 4 + 3] = 1.0f;
        }
        if (p->uv0 != NULL) memcpy(p->uv0 + i * 2, v->uv0, sizeof(float) * 2);
        if (p->uv1 != NULL) memcpy(p->uv1 + i * 2, v->uv1, sizeof(float) * 2);
        if (p->color != NULL) memcpy(p->color + i * 4, v->color, sizeof(float) * 4);
        if (p->joints != NULL) memcpy(p->joints + i * 4, v->joints, sizeof(unsigned short) * 4);
        if (p->weights != NULL) memcpy(p->weights + i * 4, v->weights, sizeof(float) * 4);
    }
done:
    free(corners);
    free(indices);
    free(vertices);
    free(face_corners);
}

static void read_meshes(const ufbx_scene *src, model_scene_t *scene, model_report_t *report) {
    size_t i, k;
    int too_many = 0;
    for (i = 0; i < src->meshes.count; i++) {
        const ufbx_mesh *mesh = src->meshes.data[i];
        int index = model_scene_add_mesh(scene, mesh->name.length > 0 ? mesh->name.data : "mesh");
        if (index < 0) return;
        for (k = 0; k < mesh->material_parts.count; k++) {
            const ufbx_mesh_part *part = &mesh->material_parts.data[k];
            const ufbx_material *material = part->index < mesh->materials.count ? mesh->materials.data[part->index] : NULL;
            read_part(mesh, part, material, &scene->meshes[index], &too_many);
        }
    }
    if (too_many) model_report_add(report, "Some points were influenced by more than 4 bones; only the 4 strongest were kept");
}

static void read_nodes(const ufbx_scene *src, model_scene_t *scene, model_report_t *report) {
    size_t i;
    for (i = 0; i < src->nodes.count; i++) {
        const ufbx_node *node = src->nodes.data[i];
        if (node->is_root) continue;
        int index = model_scene_add_node(scene, node->name.length > 0 ? node->name.data : "node", node->parent != NULL && !node->parent->is_root ? (int)node->parent->typed_id - 1 : -1);
        model_node_t *out;
        if (index < 0) return;
        out = &scene->nodes[index];
        out->translation[0] = (float)node->local_transform.translation.x;
        out->translation[1] = (float)node->local_transform.translation.y;
        out->translation[2] = (float)node->local_transform.translation.z;
        out->rotation[0] = (float)node->local_transform.rotation.x;
        out->rotation[1] = (float)node->local_transform.rotation.y;
        out->rotation[2] = (float)node->local_transform.rotation.z;
        out->rotation[3] = (float)node->local_transform.rotation.w;
        out->scale[0] = (float)node->local_transform.scale.x;
        out->scale[1] = (float)node->local_transform.scale.y;
        out->scale[2] = (float)node->local_transform.scale.z;
        if (node->mesh != NULL) {
            out->mesh = (int)node->mesh->typed_id;
            if (node->mesh->skin_deformers.count > 0) out->skin = (int)node->mesh->skin_deformers.data[0]->typed_id;
        }
        if (node->light != NULL) out->light = (int)node->light->typed_id;
        if (node->camera != NULL) model_report_add(report, "Camera '%s' is not stored in the model", node->name.length > 0 ? node->name.data : "camera");
    }
}

static void read_skins(const ufbx_scene *src, model_scene_t *scene) {
    size_t i, k;
    for (i = 0; i < src->skin_deformers.count; i++) {
        const ufbx_skin_deformer *deformer = src->skin_deformers.data[i];
        model_skin_t *skin = (model_skin_t *)model_scene_grow((void **)&scene->skins, &scene->skin_count, sizeof(model_skin_t));
        if (skin == NULL) return;
        snprintf(skin->name, sizeof(skin->name), "%s", deformer->name.length > 0 ? deformer->name.data : "skin");
        skin->joint_count = (int)deformer->clusters.count;
        skin->joint_nodes = (int *)malloc(sizeof(int) * (deformer->clusters.count > 0 ? deformer->clusters.count : 1));
        skin->inverse_bind = (float *)malloc(sizeof(float) * 16 * (deformer->clusters.count > 0 ? deformer->clusters.count : 1));
        if (skin->joint_nodes == NULL || skin->inverse_bind == NULL) return;
        for (k = 0; k < deformer->clusters.count; k++) {
            const ufbx_skin_cluster *cluster = deformer->clusters.data[k];
            skin->joint_nodes[k] = cluster->bone_node != NULL ? (int)cluster->bone_node->typed_id - 1 : 0;
            copy_matrix(&cluster->geometry_to_bone, skin->inverse_bind + k * 16);
        }
    }
}

static void light_correction(const ufbx_light *light, float q[4]) {
    float ax = 0.0f, ay = 0.0f, az = -1.0f;
    float bx = (float)light->local_direction.x, by = (float)light->local_direction.y, bz = (float)light->local_direction.z;
    float length = sqrtf(bx * bx + by * by + bz * bz), dot, cx, cy, cz, w, norm;
    q[0] = q[1] = q[2] = 0.0f;
    q[3] = 1.0f;
    if (length < 1e-6f) return;
    bx /= length; by /= length; bz /= length;
    dot = ax * bx + ay * by + az * bz;
    cx = ay * bz - az * by;
    cy = az * bx - ax * bz;
    cz = ax * by - ay * bx;
    if (dot < -0.9999f) {
        q[0] = 1.0f; q[1] = 0.0f; q[2] = 0.0f; q[3] = 0.0f;
        return;
    }
    w = 1.0f + dot;
    norm = sqrtf(cx * cx + cy * cy + cz * cz + w * w);
    q[0] = cx / norm; q[1] = cy / norm; q[2] = cz / norm; q[3] = w / norm;
}

static void multiply_quaternion(const float a[4], const float b[4], float out[4]) {
    out[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    out[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    out[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    out[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
}

static void read_lights(const ufbx_scene *src, model_scene_t *scene, model_report_t *report) {
    size_t i;
    for (i = 0; i < src->lights.count; i++) {
        const ufbx_light *light = src->lights.data[i];
        model_light_t *out = (model_light_t *)model_scene_grow((void **)&scene->lights, &scene->light_count, sizeof(model_light_t));
        size_t n;
        if (out == NULL) return;
        snprintf(out->name, sizeof(out->name), "%s", light->name.length > 0 ? light->name.data : "light");
        out->type = light->type == UFBX_LIGHT_DIRECTIONAL ? MODEL_LIGHT_DIRECTIONAL : (light->type == UFBX_LIGHT_SPOT ? MODEL_LIGHT_SPOT : MODEL_LIGHT_POINT);
        if (light->type == UFBX_LIGHT_AREA || light->type == UFBX_LIGHT_VOLUME)
            model_report_add(report, "Light '%s' was changed to a point light", out->name);
        out->color[0] = (float)light->color.x;
        out->color[1] = (float)light->color.y;
        out->color[2] = (float)light->color.z;
        out->intensity = (float)light->intensity;
        out->inner_angle = (float)light->inner_angle * 3.14159265f / 180.0f;
        out->outer_angle = (float)light->outer_angle * 3.14159265f / 180.0f;
        if (out->type != MODEL_LIGHT_POINT)
            for (n = 0; n < light->instances.count; n++) {
                float q[4], r[4];
                int node = (int)light->instances.data[n]->typed_id - 1;
                light_correction(light, q);
                multiply_quaternion(scene->nodes[node].rotation, q, r);
                memcpy(scene->nodes[node].rotation, r, sizeof(r));
            }
    }
}

static void read_animations(const ufbx_scene *src, model_scene_t *scene, model_report_t *report) {
    size_t i, n;
    for (i = 0; i < src->anim_stacks.count; i++) {
        const ufbx_anim_stack *stack = src->anim_stacks.data[i];
        ufbx_bake_opts options;
        ufbx_error error;
        ufbx_baked_anim *baked;
        model_animation_t *animation;
        memset(&options, 0, sizeof(options));
        options.trim_start_time = true;
        baked = ufbx_bake_anim(src, stack->anim, &options, &error);
        if (baked == NULL) {
            model_report_add(report, "Animation '%s' could not be read", stack->name.data);
            continue;
        }
        animation = (model_animation_t *)model_scene_grow((void **)&scene->animations, &scene->animation_count, sizeof(model_animation_t));
        if (animation == NULL) { ufbx_free_baked_anim(baked); return; }
        snprintf(animation->name, sizeof(animation->name), "%s", stack->name.length > 0 ? stack->name.data : "animation");
        animation->duration = (float)baked->playback_duration;
        for (n = 0; n < baked->nodes.count; n++) {
            const ufbx_baked_node *node = &baked->nodes.data[n];
            int kind, count, k, c;
            for (kind = 0; kind < 3; kind++) {
                model_channel_t *channel;
                int components = kind == MODEL_PATH_ROTATION ? 4 : 3;
                count = (int)(kind == MODEL_PATH_TRANSLATION ? node->translation_keys.count : (kind == MODEL_PATH_ROTATION ? node->rotation_keys.count : node->scale_keys.count));
                if (count == 0) continue;
                if (kind == MODEL_PATH_TRANSLATION ? node->constant_translation : (kind == MODEL_PATH_ROTATION ? node->constant_rotation : node->constant_scale)) continue;
                channel = (model_channel_t *)model_scene_grow((void **)&animation->channels, &animation->channel_count, sizeof(model_channel_t));
                if (channel == NULL) break;
                channel->node = (int)node->typed_id - 1;
                channel->path = kind;
                channel->interpolation = MODEL_INTERP_LINEAR;
                channel->key_count = count;
                channel->times = (float *)malloc(sizeof(float) * (size_t)count);
                channel->values = (float *)malloc(sizeof(float) * (size_t)count * (size_t)components);
                if (channel->times == NULL || channel->values == NULL) break;
                for (k = 0; k < count; k++) {
                    float *v = channel->values + k * components;
                    if (kind == MODEL_PATH_ROTATION) {
                        const ufbx_baked_quat *key = &node->rotation_keys.data[k];
                        channel->times[k] = (float)key->time;
                        v[0] = (float)key->value.x; v[1] = (float)key->value.y; v[2] = (float)key->value.z; v[3] = (float)key->value.w;
                    } else {
                        const ufbx_baked_vec3 *key = kind == MODEL_PATH_TRANSLATION ? &node->translation_keys.data[k] : &node->scale_keys.data[k];
                        channel->times[k] = (float)key->time;
                        v[0] = (float)key->value.x; v[1] = (float)key->value.y; v[2] = (float)key->value.z;
                    }
                }
                (void)c;
                if (channel->times[count - 1] > animation->duration) animation->duration = channel->times[count - 1];
            }
        }
        ufbx_free_baked_anim(baked);
        if (animation->channel_count == 0) {
            free(animation->channels);
            scene->animation_count--;
        }
    }
}

model_scene_t *model_read_fbx(const char *path, model_report_t *report) {
    ufbx_load_opts options;
    ufbx_error error;
    ufbx_scene *src;
    model_scene_t *scene;
    int *image_map;
    const char *slash;
    memset(&options, 0, sizeof(options));
    options.target_axes = ufbx_axes_right_handed_y_up;
    options.target_unit_meters = 1.0f;
    options.geometry_transform_handling = UFBX_GEOMETRY_TRANSFORM_HANDLING_HELPER_NODES;
    options.inherit_mode_handling = UFBX_INHERIT_MODE_HANDLING_COMPENSATE;
    options.pivot_handling = UFBX_PIVOT_HANDLING_ADJUST_TO_PIVOT;
    options.generate_missing_normals = true;
    src = ufbx_load_file(path, &options, &error);
    if (src == NULL) return NULL;
    scene = model_scene_create();
    image_map = (int *)malloc(sizeof(int) * (src->textures.count > 0 ? src->textures.count : 1));
    if (scene == NULL || image_map == NULL) {
        free(image_map);
        model_scene_free(scene);
        ufbx_free_scene(src);
        return NULL;
    }
    slash = strrchr(path, '/');
    if (slash == NULL) slash = strrchr(path, '\\');
    snprintf(scene->source_name, sizeof(scene->source_name), "%s", slash != NULL ? slash + 1 : path);
    {
        char *dot = strrchr(scene->source_name, '.');
        if (dot != NULL) *dot = '\0';
    }
    read_images(src, scene, image_map);
    read_materials(src, scene, image_map);
    read_meshes(src, scene, report);
    read_nodes(src, scene, report);
    read_skins(src, scene);
    read_lights(src, scene, report);
    read_animations(src, scene, report);
    free(image_map);
    ufbx_free_scene(src);
    return scene;
}
