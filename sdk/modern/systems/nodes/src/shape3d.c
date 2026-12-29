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
 * Licensed under the MIT License.
 * See the LICENSE file for details.
 */


/* @EXPORT_LIBS: -lSDL2 -lm */
/* @EXPORT_INCLUDES: -I${REBAX_SDK_ROOT}/graphics/include */
#include <stddef.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <SDL2/SDL.h>
#include "node_interface.h"
#include "shape3d.h"
#include "engine_context.h"
#include "rebax.h"
#include "rebax_shape3d.h"
#include "asset_image.h"

static int shape3d_compare(const void *a, const void *b) {
    float da = ((const shape3d_sort_t *)a)->depth;
    float db = ((const shape3d_sort_t *)b)->depth;
    return da < db ? -1 : (da > db ? 1 : 0);
}

static void shape3d_free_mesh(shape3d_instance_t *shape) {
    free(shape->vertices);
    free(shape->triangles);
    free(shape->edges);
    free(shape->view);
    free(shape->screen);
    free(shape->order);
    free(shape->geometry);
    free(shape->uvs);
    shape->uvs = NULL;
    shape->vertices = NULL;
    shape->triangles = NULL;
    shape->edges = NULL;
    shape->view = NULL;
    shape->screen = NULL;
    shape->order = NULL;
    shape->geometry = NULL;
    shape->vertex_count = shape->triangle_count = shape->edge_count = 0;
}

static void shape3d_build_mesh(shape3d_instance_t *shape) {
    int kind = shape->shape;
    int detail;
    const rebax_model_t *model = NULL;
    if (kind == SHAPE3D_IMPORT) {
        model = (const rebax_model_t *)shape->model;
        if (model == NULL || model->vertex_count <= 0 || model->triangle_count <= 0) { model = NULL; kind = SHAPE3D_CUBE; }
    }
    if (kind < 0 || (kind >= SHAPE3D_COUNT && model == NULL)) kind = SHAPE3D_CUBE;
    detail = shape3d_detail(kind, shape->detail);
    if (shape->vertices != NULL && shape->built_shape == kind && shape->built_detail == detail) return;
    shape3d_free_mesh(shape);
    if (model != NULL) shape3d_model_counts(model, &shape->vertex_count, &shape->triangle_count, &shape->edge_count);
    else shape3d_counts(kind, detail, &shape->vertex_count, &shape->triangle_count, &shape->edge_count);
    shape->vertices = (float *)malloc(sizeof(float) * 3 * (size_t)shape->vertex_count);
    shape->triangles = (unsigned short *)malloc(sizeof(unsigned short) * 3 * (size_t)shape->triangle_count);
    shape->edges = (unsigned short *)malloc(sizeof(unsigned short) * 2 * (size_t)shape->edge_count);
    shape->view = (float *)malloc(sizeof(float) * 3 * (size_t)shape->vertex_count);
    shape->screen = (float *)malloc(sizeof(float) * 2 * (size_t)shape->vertex_count);
    shape->order = (shape3d_sort_t *)malloc(sizeof(shape3d_sort_t) * (size_t)shape->triangle_count);
    shape->geometry = (SDL_Vertex *)malloc(sizeof(SDL_Vertex) * 3 * (size_t)shape->triangle_count);
    shape->uvs = (float *)malloc(sizeof(float) * 6 * (size_t)shape->triangle_count);
    if (!shape->uvs || !shape->vertices || !shape->triangles || !shape->edges || !shape->view || !shape->screen || !shape->order || !shape->geometry) {
        shape3d_free_mesh(shape);
        return;
    }
    if (model != NULL) shape3d_build_model(model, shape->vertices, shape->triangles, shape->edges);
    else shape3d_build(kind, detail, shape->vertices, shape->triangles, shape->edges);
    if (model != NULL && model->uvs != NULL) {
        int u;
        for (u = 0; u < shape->triangle_count * 6; u++) shape->uvs[u] = model->uvs[u];
    } else {
        shape3d_corner_uvs(model != NULL ? SHAPE3D_CUBE : kind, shape->vertices, shape->triangles, shape->triangle_count, shape->uvs);
    }
    shape->built_shape = kind;
    shape->built_detail = detail;
}

static SDL_Texture *shape3d_bake_texture(SDL_Renderer *renderer, const char *path, float tile_x, float tile_y, float offset_x, float offset_y) {
    int width = 0, height = 0, out_w, out_h, x, y;
    unsigned char *source, *baked;
    SDL_Texture *texture;
    float repeat_x = tile_x < 0.01f ? 0.01f : tile_x, repeat_y = tile_y < 0.01f ? 0.01f : tile_y;
    source = asset_image_load(path, &width, &height);
    if (source == NULL || width <= 0 || height <= 0) {
        asset_image_free(source);
        return NULL;
    }
    out_w = width * (repeat_x > 1.0f ? (int)ceilf(repeat_x) : 1);
    out_h = height * (repeat_y > 1.0f ? (int)ceilf(repeat_y) : 1);
    if (out_w > 1024) out_w = 1024;
    if (out_h > 1024) out_h = 1024;
    baked = (unsigned char *)malloc((size_t)out_w * 2 * (size_t)out_h * 2 * 4);
    if (baked == NULL) {
        asset_image_free(source);
        return NULL;
    }
    for (y = 0; y < out_h * 2; y++) {
        float v = ((float)(y % out_h) + 0.5f) / (float)out_h * repeat_y + offset_y;
        int sy;
        v -= floorf(v);
        sy = (int)(v * (float)height);
        if (sy >= height) sy = height - 1;
        for (x = 0; x < out_w * 2; x++) {
            float u = ((float)(x % out_w) + 0.5f) / (float)out_w * repeat_x + offset_x;
            int sx;
            u -= floorf(u);
            sx = (int)(u * (float)width);
            if (sx >= width) sx = width - 1;
            memcpy(baked + ((size_t)y * (size_t)out_w * 2 + (size_t)x) * 4, source + ((size_t)sy * (size_t)width + (size_t)sx) * 4, 4);
        }
    }
    asset_image_free(source);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, out_w * 2, out_h * 2);
    if (texture != NULL) {
        SDL_UpdateTexture(texture, NULL, baked, out_w * 2 * 4);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    }
    free(baked);
    return texture;
}

void shape3d_init(void *self) {
    shape3d_instance_t *shape = (shape3d_instance_t *)self;
    shape->vertices = NULL;
    shape->triangles = NULL;
    shape->edges = NULL;
    shape->view = NULL;
    shape->screen = NULL;
    shape->order = NULL;
    shape->geometry = NULL;
    shape->uvs = NULL;
    shape->base_texture = NULL;
    shape->texture_state = 0;
    shape->vertex_count = shape->triangle_count = shape->edge_count = 0;
    shape->built_shape = -1;
    shape->built_detail = -1;
    shape3d_build_mesh(shape);
}

void shape3d_update(void *self, float delta_time) {
    (void)self;
    (void)delta_time;
}

void shape3d_draw(void *self) {
    shape3d_instance_t *shape = (shape3d_instance_t *)self;
    SDL_Renderer *renderer = engine_context_get_renderer();
    float camera_position[3], camera_rotation[3], field_of_view, near_plane, far_plane;
    float camera_matrix[9], model_matrix[9], light[3];
    float width, height, focal;
    int base_r, base_g, base_b, i, visible = 0;
    static const float light_world[3] = { 0.349f, 0.848f, 0.399f };
    if (renderer == NULL || !shape->visible) return;
    shape3d_build_mesh(shape);
    if (shape->vertices == NULL) return;
    if (shape->texture_state == 0) {
        shape->texture_state = 2;
        if (shape->base_color_image != NULL && shape->base_color_image[0] != '\0') {
            shape->base_texture = shape3d_bake_texture(renderer, shape->base_color_image, shape->base_color_tile_x, shape->base_color_tile_y,
                                                       shape->base_color_offset_x, shape->base_color_offset_y);
            if (shape->base_texture != NULL) shape->texture_state = 1;
        }
    }
    width = (float)engine_context_get_width();
    height = (float)engine_context_get_height();
    rebax_camera3d_get(camera_position, camera_rotation, &field_of_view, &near_plane, &far_plane);
    shape3d_rotation(camera_rotation[0], camera_rotation[1], camera_rotation[2], camera_matrix);
    shape3d_rotation(shape->rotation_x, shape->rotation_y, shape->rotation_z, model_matrix);
    focal = (height * 0.5f) / tanf(field_of_view * 0.5f * 0.0174532925f);
    light[0] = light_world[0] * camera_matrix[0] + light_world[1] * camera_matrix[3] + light_world[2] * camera_matrix[6];
    light[1] = light_world[0] * camera_matrix[1] + light_world[1] * camera_matrix[4] + light_world[2] * camera_matrix[7];
    light[2] = light_world[0] * camera_matrix[2] + light_world[1] * camera_matrix[5] + light_world[2] * camera_matrix[8];
    base_r = (shape->color >> 16) & 255;
    base_g = (shape->color >> 8) & 255;
    base_b = shape->color & 255;
    for (i = 0; i < shape->vertex_count; i++) {
        float lx = shape->vertices[i * 3] * shape->scale_x;
        float ly = shape->vertices[i * 3 + 1] * shape->scale_y;
        float lz = shape->vertices[i * 3 + 2] * shape->scale_z;
        float dx = model_matrix[0] * lx + model_matrix[1] * ly + model_matrix[2] * lz + shape->position_x - camera_position[0];
        float dy = model_matrix[3] * lx + model_matrix[4] * ly + model_matrix[5] * lz + shape->position_y - camera_position[1];
        float dz = model_matrix[6] * lx + model_matrix[7] * ly + model_matrix[8] * lz + shape->position_z - camera_position[2];
        float vx = dx * camera_matrix[0] + dy * camera_matrix[3] + dz * camera_matrix[6];
        float vy = dx * camera_matrix[1] + dy * camera_matrix[4] + dz * camera_matrix[7];
        float vz = dx * camera_matrix[2] + dy * camera_matrix[5] + dz * camera_matrix[8];
        shape->view[i * 3] = vx;
        shape->view[i * 3 + 1] = vy;
        shape->view[i * 3 + 2] = vz;
        if (vz < -near_plane) {
            shape->screen[i * 2] = width * 0.5f + vx * focal / -vz;
            shape->screen[i * 2 + 1] = height * 0.5f - vy * focal / -vz;
        }
    }
    if (shape->wireframe) {
        SDL_SetRenderDrawColor(renderer, (Uint8)base_r, (Uint8)base_g, (Uint8)base_b, 255);
        for (i = 0; i < shape->edge_count; i++) {
            int a = shape->edges[i * 2], b = shape->edges[i * 2 + 1];
            if (shape->view[a * 3 + 2] >= -near_plane || shape->view[b * 3 + 2] >= -near_plane) continue;
            SDL_RenderDrawLineF(renderer, shape->screen[a * 2], shape->screen[a * 2 + 1], shape->screen[b * 2], shape->screen[b * 2 + 1]);
        }
        return;
    }
    for (i = 0; i < shape->triangle_count; i++) {
        int a = shape->triangles[i * 3], b = shape->triangles[i * 3 + 1], c = shape->triangles[i * 3 + 2];
        const float *va = shape->view + a * 3, *vb = shape->view + b * 3, *vc = shape->view + c * 3;
        float ex = vb[0] - va[0], ey = vb[1] - va[1], ez = vb[2] - va[2];
        float fx = vc[0] - va[0], fy = vc[1] - va[1], fz = vc[2] - va[2];
        float nx = ey * fz - ez * fy, ny = ez * fx - ex * fz, nz = ex * fy - ey * fx;
        float length, shade;
        if (va[2] >= -near_plane || vb[2] >= -near_plane || vc[2] >= -near_plane) continue;
        if (nx * va[0] + ny * va[1] + nz * va[2] >= 0.0f) continue;
        length = sqrtf(nx * nx + ny * ny + nz * nz);
        if (length < 0.000001f) continue;
        shade = (nx * light[0] + ny * light[1] + nz * light[2]) / length;
        shade = 0.35f + 0.65f * (shade > 0.0f ? shade : 0.0f);
        shape->order[visible].depth = (va[2] + vb[2] + vc[2]) / 3.0f;
        shape->order[visible].index = i;
        shape->order[visible].shade = shade;
        visible++;
    }
    qsort(shape->order, (size_t)visible, sizeof(shape3d_sort_t), shape3d_compare);
    for (i = 0; i < visible; i++) {
        int t = shape->order[i].index;
        float shade = shape->order[i].shade;
        SDL_Color color;
        int k;
        color.r = (Uint8)((float)base_r * shade);
        color.g = (Uint8)((float)base_g * shade);
        color.b = (Uint8)((float)base_b * shade);
        color.a = 255;
        for (k = 0; k < 3; k++) {
            int v = shape->triangles[t * 3 + k];
            shape->geometry[i * 3 + k].position.x = shape->screen[v * 2];
            shape->geometry[i * 3 + k].position.y = shape->screen[v * 2 + 1];
            shape->geometry[i * 3 + k].color = color;
            shape->geometry[i * 3 + k].tex_coord.x = 0.0f;
            shape->geometry[i * 3 + k].tex_coord.y = 0.0f;
        }
        if (shape->texture_state == 1) {
            const float *uv = shape->uvs + t * 6;
            float shift_u = floorf(uv[0] < uv[2] ? (uv[0] < uv[4] ? uv[0] : uv[4]) : (uv[2] < uv[4] ? uv[2] : uv[4]));
            float shift_v = floorf(uv[1] < uv[3] ? (uv[1] < uv[5] ? uv[1] : uv[5]) : (uv[3] < uv[5] ? uv[3] : uv[5]));
            for (k = 0; k < 3; k++) {
                shape->geometry[i * 3 + k].tex_coord.x = (uv[k * 2] - shift_u) * 0.5f;
                shape->geometry[i * 3 + k].tex_coord.y = (uv[k * 2 + 1] - shift_v) * 0.5f;
            }
        }
    }
    if (visible > 0) SDL_RenderGeometry(renderer, shape->texture_state == 1 ? shape->base_texture : NULL, shape->geometry, visible * 3, NULL, 0);
}

void shape3d_destroy(void *self) {
    shape3d_instance_t *shape = (shape3d_instance_t *)self;
    if (shape->base_texture != NULL) SDL_DestroyTexture(shape->base_texture);
    shape->base_texture = NULL;
    shape->texture_state = 0;
    shape3d_free_mesh(shape);
}

static const node_property_t shape3d_properties[] = {
    { "Position X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Position Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Position Z", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Rotation X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_ANGLE, NULL, "Transform", 1 },
    { "Rotation Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_ANGLE, NULL, "Transform", 1 },
    { "Rotation Z", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_ANGLE, NULL, "Transform", 1 },
    { "Scale X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Scale Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Scale Z", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Shape", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_ENUM, "Cube|Sphere|Cylinder|Cone|Pyramid|Plane|Torus|Import model", "Shape", 0 },
    { "Detail", NODE_PROPERTY_TYPE_INT, { .i = 16 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Shape", 0, "Shape=1,2,3,6" },
    { "Model", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 2, NODE_PROPERTY_KIND_DEFAULT, NULL, "Shape", 0, "Shape=7" },
    { "Color", NODE_PROPERTY_TYPE_INT, { .i = 16777215 }, 0, NODE_PROPERTY_KIND_COLOR, NULL, "Appearance", 2 },
    { "Wireframe", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_BOOL, NULL, "Appearance", 2 },
    { "Visible", NODE_PROPERTY_TYPE_INT, { .i = 1 }, 0, NODE_PROPERTY_KIND_BOOL, NULL, "Appearance", 2 },
    { "Base Color Image", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 1, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Base Color", 3 },
    { "Base Color Tile X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Base Color", 3, "Base Color Image=*" },
    { "Base Color Tile Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Base Color", 3, "Base Color Image=*" },
    { "Base Color Offset X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Base Color", 3, "Base Color Image=*" },
    { "Base Color Offset Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Base Color", 3, "Base Color Image=*" },
    { "Normal Image", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 3, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Normal", 3 },
    { "Normal Tile X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Normal", 3, "Normal Image=*" },
    { "Normal Tile Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Normal", 3, "Normal Image=*" },
    { "Normal Offset X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Normal", 3, "Normal Image=*" },
    { "Normal Offset Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Normal", 3, "Normal Image=*" },
    { "Roughness Image", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 3, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Roughness", 3 },
    { "Roughness Tile X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Roughness", 3, "Roughness Image=*" },
    { "Roughness Tile Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Roughness", 3, "Roughness Image=*" },
    { "Roughness Offset X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Roughness", 3, "Roughness Image=*" },
    { "Roughness Offset Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Roughness", 3, "Roughness Image=*" },
    { "Metallic Image", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 3, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Metallic", 3 },
    { "Metallic Tile X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Metallic", 3, "Metallic Image=*" },
    { "Metallic Tile Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Metallic", 3, "Metallic Image=*" },
    { "Metallic Offset X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Metallic", 3, "Metallic Image=*" },
    { "Metallic Offset Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Metallic", 3, "Metallic Image=*" },
    { "Occlusion Image", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 3, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Occlusion", 3 },
    { "Occlusion Tile X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Occlusion", 3, "Occlusion Image=*" },
    { "Occlusion Tile Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Occlusion", 3, "Occlusion Image=*" },
    { "Occlusion Offset X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Occlusion", 3, "Occlusion Image=*" },
    { "Occlusion Offset Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Occlusion", 3, "Occlusion Image=*" },
    { "Emission Image", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 3, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Emission", 3 },
    { "Emission Tile X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Emission", 3, "Emission Image=*" },
    { "Emission Tile Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Emission", 3, "Emission Image=*" },
    { "Emission Offset X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Emission", 3, "Emission Image=*" },
    { "Emission Offset Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Emission", 3, "Emission Image=*" }
};
static const size_t shape3d_offsets[] = {
    offsetof(shape3d_instance_t, position_x),
    offsetof(shape3d_instance_t, position_y),
    offsetof(shape3d_instance_t, position_z),
    offsetof(shape3d_instance_t, rotation_x),
    offsetof(shape3d_instance_t, rotation_y),
    offsetof(shape3d_instance_t, rotation_z),
    offsetof(shape3d_instance_t, scale_x),
    offsetof(shape3d_instance_t, scale_y),
    offsetof(shape3d_instance_t, scale_z),
    offsetof(shape3d_instance_t, shape),
    offsetof(shape3d_instance_t, detail),
    offsetof(shape3d_instance_t, model),
    offsetof(shape3d_instance_t, color),
    offsetof(shape3d_instance_t, wireframe),
    offsetof(shape3d_instance_t, visible),
    offsetof(shape3d_instance_t, base_color_image),
    offsetof(shape3d_instance_t, base_color_tile_x),
    offsetof(shape3d_instance_t, base_color_tile_y),
    offsetof(shape3d_instance_t, base_color_offset_x),
    offsetof(shape3d_instance_t, base_color_offset_y),
    offsetof(shape3d_instance_t, normal_image),
    offsetof(shape3d_instance_t, normal_tile_x),
    offsetof(shape3d_instance_t, normal_tile_y),
    offsetof(shape3d_instance_t, normal_offset_x),
    offsetof(shape3d_instance_t, normal_offset_y),
    offsetof(shape3d_instance_t, roughness_image),
    offsetof(shape3d_instance_t, roughness_tile_x),
    offsetof(shape3d_instance_t, roughness_tile_y),
    offsetof(shape3d_instance_t, roughness_offset_x),
    offsetof(shape3d_instance_t, roughness_offset_y),
    offsetof(shape3d_instance_t, metallic_image),
    offsetof(shape3d_instance_t, metallic_tile_x),
    offsetof(shape3d_instance_t, metallic_tile_y),
    offsetof(shape3d_instance_t, metallic_offset_x),
    offsetof(shape3d_instance_t, metallic_offset_y),
    offsetof(shape3d_instance_t, occlusion_image),
    offsetof(shape3d_instance_t, occlusion_tile_x),
    offsetof(shape3d_instance_t, occlusion_tile_y),
    offsetof(shape3d_instance_t, occlusion_offset_x),
    offsetof(shape3d_instance_t, occlusion_offset_y),
    offsetof(shape3d_instance_t, emission_image),
    offsetof(shape3d_instance_t, emission_tile_x),
    offsetof(shape3d_instance_t, emission_tile_y),
    offsetof(shape3d_instance_t, emission_offset_x),
    offsetof(shape3d_instance_t, emission_offset_y)
};
const node_interface_t shape3d_interface = {
    shape3d_init, shape3d_update, shape3d_draw, shape3d_destroy,
    shape3d_properties, (int)(sizeof(shape3d_properties) / sizeof(shape3d_properties[0])),
    sizeof(shape3d_instance_t), shape3d_offsets
};

/* @NODE type=NODE_TYPE_SHAPE_3D name=Shape3D icon=shape3d properties=shape3d_properties */
