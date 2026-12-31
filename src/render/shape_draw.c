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
#include <stdlib.h>

#include "render/shape_draw.h"
#include "editor/ui/vector_draw.h"
#include "rebax_shape3d.h"
#include "rebax_shape3d_tex.h"
#include "formats/model_loader.h"
#include "editor/core/output_log.h"
#include "formats/image_loader.h"
#include "platform/common/window.h"
#include <stdio.h>
#include <string.h>

#define CACHE_SIZE 16

typedef struct {
    int shape, detail;
    char model_path[256];
    float *uvs;
    int vertex_count, triangle_count, edge_count;
    float *vertices;
    unsigned short *triangles;
    unsigned short *edges;
    float *view;
    float *screen;
} mesh_t;

typedef struct {
    float depth;
    float shade;
    int index;
} sorted_t;

static mesh_t g_cache[CACHE_SIZE];
static int g_cache_next = 0;
static sorted_t *g_sorted = NULL;
static int g_sorted_capacity = 0;

static void mesh_free(mesh_t *mesh) {
    free(mesh->vertices);
    free(mesh->triangles);
    free(mesh->edges);
    free(mesh->view);
    free(mesh->screen);
    free(mesh->uvs);
    mesh->uvs = NULL;
    mesh->vertices = NULL;
    mesh->triangles = NULL;
    mesh->edges = NULL;
    mesh->view = NULL;
    mesh->screen = NULL;
    mesh->vertex_count = mesh->triangle_count = mesh->edge_count = 0;
    mesh->shape = -1;
}

static char g_warned_model[512];

static mesh_t *mesh_get(int shape, int detail, const char *model_path) {
    mesh_t *mesh;
    const model_data_t *model = NULL;
    const char *key = "";
    int i;
    if (shape == SHAPE3D_IMPORT) {
        if (model_path != NULL && model_path[0] != '\0') model = model_loader_get(model_path);
        if (model == NULL || model->vertex_count <= 0 || model->triangle_count <= 0) {
            if (model_path != NULL && model_path[0] != '\0' && strcmp(g_warned_model, model_path) != 0) {
                char line[700];
                snprintf(g_warned_model, sizeof(g_warned_model), "%s", model_path);
                snprintf(line, sizeof(line), "The model %s could not be opened, so a cube is shown instead.", model_path);
                output_log_error(line);
            }
            model = NULL;
            shape = SHAPE3D_CUBE;
        }
        else key = model_path;
    }
    if (shape != SHAPE3D_IMPORT && shape != SHAPE3D_CUBE && (shape < 0 || shape >= SHAPE3D_COUNT)) shape = SHAPE3D_CUBE;
    detail = shape3d_detail(shape, detail);
    for (i = 0; i < CACHE_SIZE; i++)
        if (g_cache[i].vertices != NULL && g_cache[i].shape == shape && g_cache[i].detail == detail &&
            strcmp(g_cache[i].model_path, key) == 0) return &g_cache[i];
    mesh = &g_cache[g_cache_next];
    g_cache_next = (g_cache_next + 1) % CACHE_SIZE;
    mesh_free(mesh);
    if (model != NULL) {
        mesh->vertex_count = model->vertex_count;
        mesh->triangle_count = model->triangle_count;
        mesh->edge_count = model->edge_count;
    } else {
        shape3d_counts(shape, detail, &mesh->vertex_count, &mesh->triangle_count, &mesh->edge_count);
    }
    mesh->vertices = (float *)malloc(sizeof(float) * 3 * (size_t)mesh->vertex_count);
    mesh->triangles = (unsigned short *)malloc(sizeof(unsigned short) * 3 * (size_t)mesh->triangle_count);
    mesh->edges = (unsigned short *)malloc(sizeof(unsigned short) * 2 * (size_t)(mesh->edge_count > 0 ? mesh->edge_count : 1));
    mesh->view = (float *)malloc(sizeof(float) * 3 * (size_t)mesh->vertex_count);
    mesh->screen = (float *)malloc(sizeof(float) * 2 * (size_t)mesh->vertex_count);
    mesh->uvs = (float *)malloc(sizeof(float) * 6 * (size_t)mesh->triangle_count);
    if (!mesh->vertices || !mesh->triangles || !mesh->edges || !mesh->view || !mesh->screen || !mesh->uvs) {
        mesh_free(mesh);
        return NULL;
    }
    if (model != NULL) {
        rebax_model_t shared = { model->vertex_count, model->triangle_count, model->edge_count, model->vertices, model->triangles, model->edges, model->uvs };
        shape3d_build_model(&shared, mesh->vertices, mesh->triangles, mesh->edges);
        if (model->uvs != NULL) memcpy(mesh->uvs, model->uvs, sizeof(float) * 6 * (size_t)mesh->triangle_count);
        else shape3d_corner_uvs(SHAPE3D_CUBE, mesh->vertices, mesh->triangles, mesh->triangle_count, mesh->uvs);
        strncpy(mesh->model_path, key, sizeof(mesh->model_path) - 1);
    } else {
        shape3d_build(shape, detail, mesh->vertices, mesh->triangles, mesh->edges);
        shape3d_corner_uvs(shape, mesh->vertices, mesh->triangles, mesh->triangle_count, mesh->uvs);
        mesh->model_path[0] = '\0';
    }
    mesh->shape = shape;
    mesh->detail = detail;
    return mesh;
}

#define TEXTURE_CACHE 12

typedef struct {
    char path[256];
    float tile_x, tile_y, offset_x, offset_y;
    window_texture_t *texture;
    int used;
} baked_t;

static baked_t g_baked[TEXTURE_CACHE];
static int g_baked_next = 0;

static window_texture_t *baked_get(const char *path, float tile_x, float tile_y, float offset_x, float offset_y) {
    int i, width = 0, height = 0, baked_w = 0, baked_h = 0;
    unsigned char *source, *pixels;
    baked_t *entry;
    if (path == NULL || path[0] == '\0') return NULL;
    for (i = 0; i < TEXTURE_CACHE; i++) {
        if (g_baked[i].used && strcmp(g_baked[i].path, path) == 0 && g_baked[i].tile_x == tile_x && g_baked[i].tile_y == tile_y &&
            g_baked[i].offset_x == offset_x && g_baked[i].offset_y == offset_y) return g_baked[i].texture;
    }
    entry = &g_baked[g_baked_next];
    g_baked_next = (g_baked_next + 1) % TEXTURE_CACHE;
    if (entry->used && entry->texture != NULL) window_destroy_texture(entry->texture);
    memset(entry, 0, sizeof(*entry));
    entry->used = 1;
    strncpy(entry->path, path, sizeof(entry->path) - 1);
    entry->tile_x = tile_x;
    entry->tile_y = tile_y;
    entry->offset_x = offset_x;
    entry->offset_y = offset_y;
    source = image_loader_editor_load(path, &width, &height, 0, 0, 0);
    if (source == NULL || width <= 0 || height <= 0) {
        free(source);
        return NULL;
    }
    pixels = shape3d_bake_tiles(source, width, height, tile_x, tile_y, offset_x, offset_y, &baked_w, &baked_h);
    free(source);
    if (pixels == NULL) return NULL;
    entry->texture = window_create_texture(pixels, baked_w, baked_h);
    free(pixels);
    return entry->texture;
}

static int compare_sorted(const void *a, const void *b) {
    float da = ((const sorted_t *)a)->depth;
    float db = ((const sorted_t *)b)->depth;
    return da < db ? -1 : (da > db ? 1 : 0);
}

void shape_draw_camera_from_rotation(shape_draw_camera_t *camera, const float position[3], const float rotation[3],
                                     float fov_degrees, float near_plane, float center_x, float center_y, float view_height) {
    float m[9];
    int i;
    shape3d_rotation(rotation[0], rotation[1], rotation[2], m);
    shape3d_view_basis(m, camera->right, camera->up, camera->back);
    for (i = 0; i < 3; i++) camera->eye[i] = position[i];
    camera->focal = (view_height * 0.5f) / tanf(fov_degrees * 0.5f * 0.0174532925f);
    camera->center_x = center_x;
    camera->center_y = center_y;
    camera->half_w = center_x;
    camera->half_h = view_height * 0.5f;
    camera->near_plane = near_plane;
}

void shape_draw_world_to_screen(const shape_draw_camera_t *camera, const float world[3], float *sx, float *sy, float *depth) {
    float dx = world[0] - camera->eye[0], dy = world[1] - camera->eye[1], dz = world[2] - camera->eye[2];
    float vx = dx * camera->right[0] + dy * camera->right[1] + dz * camera->right[2];
    float vy = dx * camera->up[0] + dy * camera->up[1] + dz * camera->up[2];
    float vz = dx * camera->back[0] + dy * camera->back[1] + dz * camera->back[2];
    *depth = -vz;
    if (vz > -camera->near_plane) {
        *sx = *sy = 0.0f;
        return;
    }
    *sx = camera->center_x + vx * camera->focal / -vz;
    *sy = camera->center_y - vy * camera->focal / -vz;
}

static void project_mesh(const shape_draw_camera_t *camera, mesh_t *mesh, const float transform[9]) {
    float model[9];
    int i;
    shape3d_rotation(transform[3], transform[4], transform[5], model);
    for (i = 0; i < mesh->vertex_count; i++) {
        float lx = mesh->vertices[i * 3] * transform[6];
        float ly = mesh->vertices[i * 3 + 1] * transform[7];
        float lz = mesh->vertices[i * 3 + 2] * transform[8];
        float dx = model[0] * lx + model[1] * ly + model[2] * lz + transform[0] - camera->eye[0];
        float dy = model[3] * lx + model[4] * ly + model[5] * lz + transform[1] - camera->eye[1];
        float dz = model[6] * lx + model[7] * ly + model[8] * lz + transform[2] - camera->eye[2];
        float vx = dx * camera->right[0] + dy * camera->right[1] + dz * camera->right[2];
        float vy = dx * camera->up[0] + dy * camera->up[1] + dz * camera->up[2];
        float vz = dx * camera->back[0] + dy * camera->back[1] + dz * camera->back[2];
        mesh->view[i * 3] = vx;
        mesh->view[i * 3 + 1] = vy;
        mesh->view[i * 3 + 2] = vz;
        if (vz < -camera->near_plane) {
            mesh->screen[i * 2] = camera->center_x + vx * camera->focal / -vz;
            mesh->screen[i * 2 + 1] = camera->center_y - vy * camera->focal / -vz;
        }
    }
}

int shape_draw_pick(const shape_draw_camera_t *camera, const shape_draw_params_t *params,
                    float screen_x, float screen_y, float *depth) {
    mesh_t *mesh = mesh_get(params->shape, params->detail, params->model_path);
    float best = 1.0e30f;
    int i, hit = 0;
    if (mesh == NULL) return 0;
    project_mesh(camera, mesh, params->transform);
    for (i = 0; i < mesh->triangle_count; i++) {
        int a = mesh->triangles[i * 3], b = mesh->triangles[i * 3 + 1], c = mesh->triangles[i * 3 + 2];
        const float *va = mesh->view + a * 3, *vb = mesh->view + b * 3, *vc = mesh->view + c * 3;
        const float *pa = mesh->screen + a * 2, *pb = mesh->screen + b * 2, *pc = mesh->screen + c * 2;
        float d, w0, w1, w2, z;
        if (va[2] >= -camera->near_plane || vb[2] >= -camera->near_plane || vc[2] >= -camera->near_plane) continue;
        d = (pb[1] - pc[1]) * (pa[0] - pc[0]) + (pc[0] - pb[0]) * (pa[1] - pc[1]);
        if (fabsf(d) < 0.0001f) continue;
        w0 = ((pb[1] - pc[1]) * (screen_x - pc[0]) + (pc[0] - pb[0]) * (screen_y - pc[1])) / d;
        w1 = ((pc[1] - pa[1]) * (screen_x - pc[0]) + (pa[0] - pc[0]) * (screen_y - pc[1])) / d;
        w2 = 1.0f - w0 - w1;
        if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
        if (!params->wireframe) {
            float ex = vb[0] - va[0], ey = vb[1] - va[1], ez = vb[2] - va[2];
            float fx = vc[0] - va[0], fy = vc[1] - va[1], fz = vc[2] - va[2];
            float nx = ey * fz - ez * fy, ny = ez * fx - ex * fz, nz = ex * fy - ey * fx;
            if (nx * va[0] + ny * va[1] + nz * va[2] >= 0.0f) continue;
        }
        z = -(w0 * va[2] + w1 * vb[2] + w2 * vc[2]);
        if (z < best) { best = z; hit = 1; }
    }
    if (hit && depth != NULL) *depth = best;
    return hit;
}

static shape3d_batch_t g_batch;

static shape3d_screen_t screen_of(const shape_draw_camera_t *camera) {
    shape3d_screen_t screen;
    screen.focal = camera->focal;
    screen.center_x = camera->center_x;
    screen.center_y = camera->center_y;
    screen.half_w = camera->half_w;
    screen.half_h = camera->half_h;
    screen.near_plane = camera->near_plane;
    return screen;
}

void shape_draw_mesh(const shape_draw_camera_t *camera, const shape_draw_params_t *params) {
    shape3d_screen_t screen = screen_of(camera);
    float light[3], near_plane = camera->near_plane;
    int color = params->color, wireframe = params->wireframe, selected = params->selected;
    int base_r = (color >> 16) & 255, base_g = (color >> 8) & 255, base_b = color & 255;
    int visible = 0, i;
    mesh_t *mesh = mesh_get(params->shape, params->detail, params->model_path);
    window_texture_t *texture = NULL;
    if (mesh == NULL) return;
    if (!wireframe) texture = baked_get(params->texture_path, params->tile_x, params->tile_y, params->offset_x, params->offset_y);
    shape3d_light_view(camera->right, camera->up, camera->back, light);
    project_mesh(camera, mesh, params->transform);
    if (!wireframe) {
        if (g_sorted_capacity < mesh->triangle_count) {
            free(g_sorted);
            g_sorted = (sorted_t *)malloc(sizeof(sorted_t) * (size_t)mesh->triangle_count);
            g_sorted_capacity = g_sorted != NULL ? mesh->triangle_count : 0;
        }
        if (g_sorted != NULL) {
            for (i = 0; i < mesh->triangle_count; i++) {
                const float *va = mesh->view + mesh->triangles[i * 3] * 3, *vb = mesh->view + mesh->triangles[i * 3 + 1] * 3;
                const float *vc = mesh->view + mesh->triangles[i * 3 + 2] * 3;
                if (!shape3d_face(va, vb, vc, light, near_plane, &g_sorted[visible].shade, &g_sorted[visible].depth)) continue;
                g_sorted[visible].index = i;
                visible++;
            }
            qsort(g_sorted, (size_t)visible, sizeof(sorted_t), compare_sorted);
            if (texture != NULL) {
                g_batch.count = 0;
                for (i = 0; i < visible; i++) {
                    int t = g_sorted[i].index;
                    float shade = g_sorted[i].shade;
                    unsigned char rgb[3];
                    rgb[0] = (unsigned char)((float)base_r * shade);
                    rgb[1] = (unsigned char)((float)base_g * shade);
                    rgb[2] = (unsigned char)((float)base_b * shade);
                    shape3d_batch_triangle(&g_batch, &screen, mesh->view + mesh->triangles[t * 3] * 3,
                                           mesh->view + mesh->triangles[t * 3 + 1] * 3, mesh->view + mesh->triangles[t * 3 + 2] * 3,
                                           mesh->uvs + t * 6, rgb);
                }
                if (g_batch.count >= 3) window_draw_triangles_textured(texture, g_batch.xy, g_batch.uv, g_batch.rgba, g_batch.count);
                visible = 0;
            }
            vd_begin();
            for (i = 0; i < visible; i++) {
                int t = g_sorted[i].index, k, n;
                float shade = g_sorted[i].shade;
                shape3d_clipv_t in[3], out[4];
                for (k = 0; k < 3; k++) {
                    const float *vv = mesh->view + mesh->triangles[t * 3 + k] * 3;
                    in[k].x = vv[0];
                    in[k].y = vv[1];
                    in[k].z = vv[2];
                    in[k].u = in[k].v = 0.0f;
                }
                n = shape3d_clip_near(in, out, near_plane);
                for (k = 1; k + 1 < n; k++) {
                    float ax, ay, bx, by, cx, cy;
                    shape3d_project(&screen, &out[0], &ax, &ay);
                    shape3d_project(&screen, &out[k], &bx, &by);
                    shape3d_project(&screen, &out[k + 1], &cx, &cy);
                    vd_triangle_flat(ax, ay, bx, by, cx, cy,
                                     (int)((float)base_r * shade), (int)((float)base_g * shade), (int)((float)base_b * shade), 1.0f);
                }
            }
            vd_end();
        }
    }
    vd_begin();
    if (wireframe || selected) {
        int line_r = wireframe ? base_r : 255, line_g = wireframe ? base_g : 170, line_b = wireframe ? base_b : 40;
        float thickness = wireframe ? 1.2f : 1.3f;
        float alpha = wireframe ? 1.0f : 0.45f;
        for (i = 0; i < mesh->edge_count; i++) {
            int a = mesh->edges[i * 2], b = mesh->edges[i * 2 + 1];
            shape3d_clipv_t p, q;
            float ax, ay, bx, by;
            p.x = mesh->view[a * 3]; p.y = mesh->view[a * 3 + 1]; p.z = mesh->view[a * 3 + 2]; p.u = p.v = 0.0f;
            q.x = mesh->view[b * 3]; q.y = mesh->view[b * 3 + 1]; q.z = mesh->view[b * 3 + 2]; q.u = q.v = 0.0f;
            if (!shape3d_clip_edge(&p, &q, near_plane)) continue;
            shape3d_project(&screen, &p, &ax, &ay);
            shape3d_project(&screen, &q, &bx, &by);
            vd_line(ax, ay, bx, by, thickness, line_r, line_g, line_b, alpha);
        }
    }
    vd_end();
}
