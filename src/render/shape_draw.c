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
#include "formats/model_loader.h"
#include "formats/image_loader.h"
#include "platform/common/window.h"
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

static mesh_t *mesh_get(int shape, int detail, const char *model_path) {
    mesh_t *mesh;
    const model_data_t *model = NULL;
    const char *key = "";
    int i;
    if (shape == SHAPE3D_IMPORT) {
        if (model_path != NULL && model_path[0] != '\0') model = model_loader_get(model_path);
        if (model == NULL || model->vertex_count <= 0 || model->triangle_count <= 0) { model = NULL; shape = SHAPE3D_CUBE; }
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
    int i, width = 0, height = 0, out_w, out_h, x, y;
    unsigned char *source, *pixels;
    baked_t *entry;
    float repeat_x = tile_x < 0.01f ? 0.01f : tile_x, repeat_y = tile_y < 0.01f ? 0.01f : tile_y;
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
    out_w = width * (repeat_x > 1.0f ? (int)ceilf(repeat_x) : 1);
    out_h = height * (repeat_y > 1.0f ? (int)ceilf(repeat_y) : 1);
    if (out_w > 1024) out_w = 1024;
    if (out_h > 1024) out_h = 1024;
    pixels = (unsigned char *)malloc((size_t)out_w * 2 * (size_t)out_h * 2 * 4);
    if (pixels == NULL) {
        free(source);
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
            memcpy(pixels + ((size_t)y * (size_t)out_w * 2 + (size_t)x) * 4, source + ((size_t)sy * (size_t)width + (size_t)sx) * 4, 4);
        }
    }
    free(source);
    entry->texture = window_create_texture(pixels, out_w * 2, out_h * 2);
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
    for (i = 0; i < 3; i++) {
        camera->eye[i] = position[i];
        camera->right[i] = m[i * 3];
        camera->up[i] = m[i * 3 + 1];
        camera->back[i] = m[i * 3 + 2];
    }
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

typedef struct {
    float x, y, z, u, v;
} clipv_t;

#define BATCH_START 3072
#define BATCH_MAX 240000
#define SPLIT_PIXELS 24.0f
#define SPLIT_ERROR_PIXELS 1.5f
#define SPLIT_LEVELS 10
#define SEAM_PIXELS 0.7f

static float *s_xy = NULL, *s_uv = NULL;
static unsigned char *s_rgba = NULL;
static int s_count = 0, s_capacity = 0;

static int batch_reserve(int extra) {
    int cap = s_capacity > 0 ? s_capacity : BATCH_START;
    float *xy, *uv;
    unsigned char *rgba;
    if (s_count + extra <= s_capacity) return 1;
    while (cap < s_count + extra) cap *= 2;
    if (cap > BATCH_MAX) return 0;
    xy = (float *)realloc(s_xy, sizeof(float) * 2 * (size_t)cap);
    if (xy == NULL) return 0;
    s_xy = xy;
    uv = (float *)realloc(s_uv, sizeof(float) * 2 * (size_t)cap);
    if (uv == NULL) return 0;
    s_uv = uv;
    rgba = (unsigned char *)realloc(s_rgba, 4 * (size_t)cap);
    if (rgba == NULL) return 0;
    s_rgba = rgba;
    s_capacity = cap;
    return 1;
}

static void project_view(const shape_draw_camera_t *camera, const clipv_t *v, float *sx, float *sy) {
    float depth = -v->z;
    *sx = camera->center_x + v->x * camera->focal / depth;
    *sy = camera->center_y - v->y * camera->focal / depth;
}

static int clip_near_triangle(const clipv_t in[3], clipv_t out[4], float near_plane) {
    float limit = -near_plane;
    int count = 0, i;
    for (i = 0; i < 3; i++) {
        const clipv_t *a = &in[i], *b = &in[(i + 1) % 3];
        int a_front = a->z < limit, b_front = b->z < limit;
        if (a_front) out[count++] = *a;
        if (a_front != b_front) {
            float t = (limit - a->z) / (b->z - a->z);
            clipv_t c;
            c.x = a->x + (b->x - a->x) * t;
            c.y = a->y + (b->y - a->y) * t;
            c.z = limit;
            c.u = a->u + (b->u - a->u) * t;
            c.v = a->v + (b->v - a->v) * t;
            out[count++] = c;
        }
    }
    return count;
}

static clipv_t middle_of(const clipv_t *a, const clipv_t *b) {
    clipv_t m;
    m.x = (a->x + b->x) * 0.5f;
    m.y = (a->y + b->y) * 0.5f;
    m.z = (a->z + b->z) * 0.5f;
    m.u = (a->u + b->u) * 0.5f;
    m.v = (a->v + b->v) * 0.5f;
    return m;
}

static void emit_textured(const shape_draw_camera_t *camera, const clipv_t t[3], const unsigned char rgb[3], int level) {
    float sx[3], sy[3], near_depth, far_depth, widest = 0.0f;
    int k;
    for (k = 0; k < 3; k++) project_view(camera, &t[k], &sx[k], &sy[k]);
    near_depth = far_depth = -t[0].z;
    for (k = 1; k < 3; k++) {
        float depth = -t[k].z;
        if (depth < near_depth) near_depth = depth;
        if (depth > far_depth) far_depth = depth;
    }
    for (k = 0; k < 3; k++) {
        int n = (k + 1) % 3;
        float edge = fabsf(sx[n] - sx[k]) + fabsf(sy[n] - sy[k]);
        if (edge > widest) widest = edge;
    }
    {
        float reach_x = (camera->half_w > 1.0f ? camera->half_w : camera->focal * 4.0f) + 64.0f;
        float reach_y = (camera->half_h > 1.0f ? camera->half_h : camera->focal * 4.0f) + 64.0f;
        if ((sx[0] < camera->center_x - reach_x && sx[1] < camera->center_x - reach_x && sx[2] < camera->center_x - reach_x) ||
            (sx[0] > camera->center_x + reach_x && sx[1] > camera->center_x + reach_x && sx[2] > camera->center_x + reach_x) ||
            (sy[0] < camera->center_y - reach_y && sy[1] < camera->center_y - reach_y && sy[2] < camera->center_y - reach_y) ||
            (sy[0] > camera->center_y + reach_y && sy[1] > camera->center_y + reach_y && sy[2] > camera->center_y + reach_y)) return;
    }
    if (level < SPLIT_LEVELS && widest > SPLIT_PIXELS && widest * (far_depth / near_depth - 1.0f) > SPLIT_ERROR_PIXELS && s_count + 12 <= BATCH_MAX) {
        clipv_t m01 = middle_of(&t[0], &t[1]), m12 = middle_of(&t[1], &t[2]), m20 = middle_of(&t[2], &t[0]);
        clipv_t a[3] = { t[0], m01, m20 }, b[3] = { m01, t[1], m12 }, c[3] = { m20, m12, t[2] }, d[3] = { m01, m12, m20 };
        emit_textured(camera, a, rgb, level + 1);
        emit_textured(camera, b, rgb, level + 1);
        emit_textured(camera, c, rgb, level + 1);
        emit_textured(camera, d, rgb, level + 1);
        return;
    }
    if (!batch_reserve(3)) return;
    if (level > 0) {
        float mx = (sx[0] + sx[1] + sx[2]) / 3.0f, my = (sy[0] + sy[1] + sy[2]) / 3.0f;
        for (k = 0; k < 3; k++) {
            float dx = sx[k] - mx, dy = sy[k] - my, length = sqrtf(dx * dx + dy * dy);
            if (length > 0.001f) {
                sx[k] += dx / length * SEAM_PIXELS;
                sy[k] += dy / length * SEAM_PIXELS;
            }
        }
    }
    for (k = 0; k < 3; k++) {
        int o = s_count + k;
        s_xy[o * 2] = sx[k];
        s_xy[o * 2 + 1] = sy[k];
        s_uv[o * 2] = t[k].u;
        s_uv[o * 2 + 1] = t[k].v;
        s_rgba[o * 4] = rgb[0];
        s_rgba[o * 4 + 1] = rgb[1];
        s_rgba[o * 4 + 2] = rgb[2];
        s_rgba[o * 4 + 3] = 255;
    }
    s_count += 3;
}

void shape_draw_mesh(const shape_draw_camera_t *camera, const shape_draw_params_t *params) {
    static const float light_world[3] = { 0.349f, 0.848f, 0.399f };
    float light[3], near_plane = camera->near_plane;
    int color = params->color, wireframe = params->wireframe, selected = params->selected;
    int base_r = (color >> 16) & 255, base_g = (color >> 8) & 255, base_b = color & 255;
    int visible = 0, i;
    mesh_t *mesh = mesh_get(params->shape, params->detail, params->model_path);
    window_texture_t *texture = NULL;
    if (mesh == NULL) return;
    if (!wireframe) texture = baked_get(params->texture_path, params->tile_x, params->tile_y, params->offset_x, params->offset_y);
    light[0] = light_world[0] * camera->right[0] + light_world[1] * camera->right[1] + light_world[2] * camera->right[2];
    light[1] = light_world[0] * camera->up[0] + light_world[1] * camera->up[1] + light_world[2] * camera->up[2];
    light[2] = light_world[0] * camera->back[0] + light_world[1] * camera->back[1] + light_world[2] * camera->back[2];
    project_mesh(camera, mesh, params->transform);
    if (!wireframe) {
        if (g_sorted_capacity < mesh->triangle_count) {
            free(g_sorted);
            g_sorted = (sorted_t *)malloc(sizeof(sorted_t) * (size_t)mesh->triangle_count);
            g_sorted_capacity = g_sorted != NULL ? mesh->triangle_count : 0;
        }
        if (g_sorted != NULL) {
            for (i = 0; i < mesh->triangle_count; i++) {
                int a = mesh->triangles[i * 3], b = mesh->triangles[i * 3 + 1], c = mesh->triangles[i * 3 + 2];
                const float *va = mesh->view + a * 3, *vb = mesh->view + b * 3, *vc = mesh->view + c * 3;
                float ex = vb[0] - va[0], ey = vb[1] - va[1], ez = vb[2] - va[2];
                float fx = vc[0] - va[0], fy = vc[1] - va[1], fz = vc[2] - va[2];
                float nx = ey * fz - ez * fy, ny = ez * fx - ex * fz, nz = ex * fy - ey * fx;
                float length, shade, za, zb, zc;
                if (va[2] >= -near_plane && vb[2] >= -near_plane && vc[2] >= -near_plane) continue;
                if (nx * va[0] + ny * va[1] + nz * va[2] >= 0.0f) continue;
                length = sqrtf(nx * nx + ny * ny + nz * nz);
                if (length < 0.000001f) continue;
                shade = (nx * light[0] + ny * light[1] + nz * light[2]) / length;
                shade = 0.35f + 0.65f * (shade > 0.0f ? shade : 0.0f);
                za = va[2] < -near_plane ? va[2] : -near_plane;
                zb = vb[2] < -near_plane ? vb[2] : -near_plane;
                zc = vc[2] < -near_plane ? vc[2] : -near_plane;
                g_sorted[visible].depth = (za + zb + zc) / 3.0f;
                g_sorted[visible].shade = shade;
                g_sorted[visible].index = i;
                visible++;
            }
            qsort(g_sorted, (size_t)visible, sizeof(sorted_t), compare_sorted);
            if (texture != NULL) s_count = 0;
            if (texture != NULL && visible > 0) {
                for (i = 0; i < visible; i++) {
                    int t = g_sorted[i].index, k;
                    float shade = g_sorted[i].shade;
                    const float *uv = mesh->uvs + t * 6;
                    float lo_u = uv[0] < uv[2] ? (uv[0] < uv[4] ? uv[0] : uv[4]) : (uv[2] < uv[4] ? uv[2] : uv[4]);
                    float lo_v = uv[1] < uv[3] ? (uv[1] < uv[5] ? uv[1] : uv[5]) : (uv[3] < uv[5] ? uv[3] : uv[5]);
                    float shift_u = floorf(lo_u), shift_v = floorf(lo_v);
                    unsigned char rgb[3];
                    clipv_t in[3], out[4];
                    int n;
                    rgb[0] = (unsigned char)((float)base_r * shade);
                    rgb[1] = (unsigned char)((float)base_g * shade);
                    rgb[2] = (unsigned char)((float)base_b * shade);
                    for (k = 0; k < 3; k++) {
                        const float *vv = mesh->view + mesh->triangles[t * 3 + k] * 3;
                        in[k].x = vv[0];
                        in[k].y = vv[1];
                        in[k].z = vv[2];
                        in[k].u = (uv[k * 2] - shift_u) * 0.5f;
                        in[k].v = (uv[k * 2 + 1] - shift_v) * 0.5f;
                    }
                    n = clip_near_triangle(in, out, near_plane);
                    for (k = 1; k + 1 < n; k++) {
                        clipv_t tri[3];
                        tri[0] = out[0];
                        tri[1] = out[k];
                        tri[2] = out[k + 1];
                        emit_textured(camera, tri, rgb, 0);
                    }
                }
                if (s_count >= 3) window_draw_triangles_textured(texture, s_xy, s_uv, s_rgba, s_count);
                visible = 0;
            }
            vd_begin();
            for (i = 0; i < visible; i++) {
                int t = g_sorted[i].index, k, n;
                float shade = g_sorted[i].shade;
                clipv_t in[3], out[4];
                for (k = 0; k < 3; k++) {
                    const float *vv = mesh->view + mesh->triangles[t * 3 + k] * 3;
                    in[k].x = vv[0];
                    in[k].y = vv[1];
                    in[k].z = vv[2];
                    in[k].u = in[k].v = 0.0f;
                }
                n = clip_near_triangle(in, out, near_plane);
                for (k = 1; k + 1 < n; k++) {
                    float ax, ay, bx, by, cx, cy;
                    project_view(camera, &out[0], &ax, &ay);
                    project_view(camera, &out[k], &bx, &by);
                    project_view(camera, &out[k + 1], &cx, &cy);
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
            clipv_t p, q;
            float ax, ay, bx, by;
            p.x = mesh->view[a * 3]; p.y = mesh->view[a * 3 + 1]; p.z = mesh->view[a * 3 + 2]; p.u = p.v = 0.0f;
            q.x = mesh->view[b * 3]; q.y = mesh->view[b * 3 + 1]; q.z = mesh->view[b * 3 + 2]; q.u = q.v = 0.0f;
            if (p.z >= -near_plane && q.z >= -near_plane) continue;
            if (p.z >= -near_plane || q.z >= -near_plane) {
                clipv_t *behind = p.z >= -near_plane ? &p : &q, *front = p.z >= -near_plane ? &q : &p;
                float t = (-near_plane - behind->z) / (front->z - behind->z);
                behind->x += (front->x - behind->x) * t;
                behind->y += (front->y - behind->y) * t;
                behind->z = -near_plane;
            }
            project_view(camera, &p, &ax, &ay);
            project_view(camera, &q, &bx, &by);
            vd_line(ax, ay, bx, by, thickness, line_r, line_g, line_b, alpha);
        }
    }
    vd_end();
}
