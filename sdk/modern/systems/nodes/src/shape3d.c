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
#include "rebax_shape3d_tex.h"
#include "asset_image.h"

static int shape3d_compare(const void *a, const void *b) {
    float da = ((const shape3d_sort_t *)a)->depth;
    float db = ((const shape3d_sort_t *)b)->depth;
    return da < db ? -1 : (da > db ? 1 : 0);
}

static shape3d_batch_t g_batch;
static SDL_Vertex *g_vertices = NULL;
static int g_vertex_count = 0, g_vertex_capacity = 0;

static int shape3d_vertices_reserve(int extra) {
    int cap = g_vertex_capacity > 0 ? g_vertex_capacity : SHAPE3D_BATCH_START;
    SDL_Vertex *grown;
    if (g_vertex_count + extra <= g_vertex_capacity) return 1;
    while (cap < g_vertex_count + extra) cap *= 2;
    grown = (SDL_Vertex *)realloc(g_vertices, sizeof(SDL_Vertex) * (size_t)cap);
    if (grown == NULL) return 0;
    g_vertices = grown;
    g_vertex_capacity = cap;
    return 1;
}

static void shape3d_push_vertex(float x, float y, float u, float v, const unsigned char *rgb) {
    SDL_Vertex *vertex = &g_vertices[g_vertex_count++];
    vertex->position.x = x;
    vertex->position.y = y;
    vertex->color.r = rgb[0];
    vertex->color.g = rgb[1];
    vertex->color.b = rgb[2];
    vertex->color.a = 255;
    vertex->tex_coord.x = u;
    vertex->tex_coord.y = v;
}

static void shape3d_free_mesh(shape3d_instance_t *shape) {
    free(shape->vertices);
    free(shape->triangles);
    free(shape->edges);
    free(shape->view);
    free(shape->order);
    free(shape->uvs);
    shape->uvs = NULL;
    shape->vertices = NULL;
    shape->triangles = NULL;
    shape->edges = NULL;
    shape->view = NULL;
    shape->order = NULL;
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
    shape->order = (shape3d_sort_t *)malloc(sizeof(shape3d_sort_t) * (size_t)shape->triangle_count);
    shape->uvs = (float *)malloc(sizeof(float) * 6 * (size_t)shape->triangle_count);
    if (!shape->uvs || !shape->vertices || !shape->triangles || !shape->edges || !shape->view || !shape->order) {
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
    int width = 0, height = 0, baked_w = 0, baked_h = 0;
    unsigned char *source, *baked;
    SDL_Texture *texture;
    source = asset_image_load(path, &width, &height);
    if (source == NULL || width <= 0 || height <= 0) {
        asset_image_free(source);
        return NULL;
    }
    baked = shape3d_bake_tiles(source, width, height, tile_x, tile_y, offset_x, offset_y, &baked_w, &baked_h);
    asset_image_free(source);
    if (baked == NULL) return NULL;
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, baked_w, baked_h);
    if (texture != NULL) {
        SDL_UpdateTexture(texture, NULL, baked, baked_w * 4);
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
    shape->order = NULL;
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
    float camera_matrix[9], model_matrix[9], light[3], right[3], up[3], back[3];
    float width, height;
    int base_r, base_g, base_b, i, visible = 0;
    shape3d_screen_t screen;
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
    shape3d_view_basis(camera_matrix, right, up, back);
    shape3d_light_view(right, up, back, light);
    screen.focal = (height * 0.5f) / tanf(field_of_view * 0.5f * 0.0174532925f);
    screen.center_x = screen.half_w = width * 0.5f;
    screen.center_y = screen.half_h = height * 0.5f;
    screen.near_plane = near_plane;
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
        shape->view[i * 3] = dx * right[0] + dy * right[1] + dz * right[2];
        shape->view[i * 3 + 1] = dx * up[0] + dy * up[1] + dz * up[2];
        shape->view[i * 3 + 2] = dx * back[0] + dy * back[1] + dz * back[2];
    }
    if (shape->wireframe) {
        SDL_SetRenderDrawColor(renderer, (Uint8)base_r, (Uint8)base_g, (Uint8)base_b, 255);
        for (i = 0; i < shape->edge_count; i++) {
            int a = shape->edges[i * 2], b = shape->edges[i * 2 + 1];
            shape3d_clipv_t p, q;
            float ax, ay, bx, by;
            p.x = shape->view[a * 3]; p.y = shape->view[a * 3 + 1]; p.z = shape->view[a * 3 + 2]; p.u = p.v = 0.0f;
            q.x = shape->view[b * 3]; q.y = shape->view[b * 3 + 1]; q.z = shape->view[b * 3 + 2]; q.u = q.v = 0.0f;
            if (!shape3d_clip_edge(&p, &q, near_plane)) continue;
            shape3d_project(&screen, &p, &ax, &ay);
            shape3d_project(&screen, &q, &bx, &by);
            SDL_RenderDrawLineF(renderer, ax, ay, bx, by);
        }
        return;
    }
    for (i = 0; i < shape->triangle_count; i++) {
        const float *va = shape->view + shape->triangles[i * 3] * 3, *vb = shape->view + shape->triangles[i * 3 + 1] * 3;
        const float *vc = shape->view + shape->triangles[i * 3 + 2] * 3;
        if (!shape3d_face(va, vb, vc, light, near_plane, &shape->order[visible].shade, &shape->order[visible].depth)) continue;
        shape->order[visible].index = i;
        visible++;
    }
    qsort(shape->order, (size_t)visible, sizeof(shape3d_sort_t), shape3d_compare);
    g_vertex_count = 0;
    if (shape->texture_state == 1) g_batch.count = 0;
    for (i = 0; i < visible; i++) {
        int t = shape->order[i].index, k, n;
        float shade = shape->order[i].shade;
        unsigned char rgb[3];
        rgb[0] = (unsigned char)((float)base_r * shade);
        rgb[1] = (unsigned char)((float)base_g * shade);
        rgb[2] = (unsigned char)((float)base_b * shade);
        if (shape->texture_state == 1) {
            shape3d_batch_triangle(&g_batch, &screen, shape->view + shape->triangles[t * 3] * 3, shape->view + shape->triangles[t * 3 + 1] * 3,
                                   shape->view + shape->triangles[t * 3 + 2] * 3, shape->uvs + t * 6, rgb);
        } else {
            shape3d_clipv_t in[3], out[4];
            for (k = 0; k < 3; k++) {
                const float *vv = shape->view + shape->triangles[t * 3 + k] * 3;
                in[k].x = vv[0];
                in[k].y = vv[1];
                in[k].z = vv[2];
                in[k].u = in[k].v = 0.0f;
            }
            n = shape3d_clip_near(in, out, near_plane);
            for (k = 1; k + 1 < n; k++) {
                float ax, ay, bx, by, cx, cy;
                if (!shape3d_vertices_reserve(3)) return;
                shape3d_project(&screen, &out[0], &ax, &ay);
                shape3d_project(&screen, &out[k], &bx, &by);
                shape3d_project(&screen, &out[k + 1], &cx, &cy);
                shape3d_push_vertex(ax, ay, 0.0f, 0.0f, rgb);
                shape3d_push_vertex(bx, by, 0.0f, 0.0f, rgb);
                shape3d_push_vertex(cx, cy, 0.0f, 0.0f, rgb);
            }
        }
    }
    if (shape->texture_state == 1) {
        if (g_batch.count < 3 || !shape3d_vertices_reserve(g_batch.count)) return;
        for (i = 0; i < g_batch.count; i++)
            shape3d_push_vertex(g_batch.xy[i * 2], g_batch.xy[i * 2 + 1], g_batch.uv[i * 2], g_batch.uv[i * 2 + 1], g_batch.rgba + i * 4);
    }
    if (g_vertex_count >= 3) SDL_RenderGeometry(renderer, shape->texture_state == 1 ? shape->base_texture : NULL, g_vertices, g_vertex_count, NULL, 0);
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
