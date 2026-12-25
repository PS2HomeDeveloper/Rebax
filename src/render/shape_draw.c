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

#define CACHE_SIZE 16

typedef struct {
    int shape, detail;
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
    mesh->vertices = NULL;
    mesh->triangles = NULL;
    mesh->edges = NULL;
    mesh->view = NULL;
    mesh->screen = NULL;
    mesh->vertex_count = mesh->triangle_count = mesh->edge_count = 0;
    mesh->shape = -1;
}

static mesh_t *mesh_get(int shape, int detail) {
    mesh_t *mesh;
    int i;
    for (i = 0; i < CACHE_SIZE; i++)
        if (g_cache[i].vertices != NULL && g_cache[i].shape == shape && g_cache[i].detail == detail) return &g_cache[i];
    mesh = &g_cache[g_cache_next];
    g_cache_next = (g_cache_next + 1) % CACHE_SIZE;
    mesh_free(mesh);
    shape3d_counts(shape, detail, &mesh->vertex_count, &mesh->triangle_count, &mesh->edge_count);
    mesh->vertices = (float *)malloc(sizeof(float) * 3 * (size_t)mesh->vertex_count);
    mesh->triangles = (unsigned short *)malloc(sizeof(unsigned short) * 3 * (size_t)mesh->triangle_count);
    mesh->edges = (unsigned short *)malloc(sizeof(unsigned short) * 2 * (size_t)mesh->edge_count);
    mesh->view = (float *)malloc(sizeof(float) * 3 * (size_t)mesh->vertex_count);
    mesh->screen = (float *)malloc(sizeof(float) * 2 * (size_t)mesh->vertex_count);
    if (!mesh->vertices || !mesh->triangles || !mesh->edges || !mesh->view || !mesh->screen) {
        mesh_free(mesh);
        return NULL;
    }
    shape3d_build(shape, detail, mesh->vertices, mesh->triangles, mesh->edges);
    mesh->shape = shape;
    mesh->detail = detail;
    return mesh;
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

void shape_draw_mesh(const shape_draw_camera_t *camera, int shape, int detail, const float transform[9],
                     int color, int wireframe, int selected) {
    static const float light_world[3] = { 0.349f, 0.848f, 0.399f };
    float model[9], light[3], near_plane = camera->near_plane;
    int base_r = (color >> 16) & 255, base_g = (color >> 8) & 255, base_b = color & 255;
    int visible = 0, i;
    mesh_t *mesh;
    if (shape < 0 || shape >= SHAPE3D_COUNT) shape = SHAPE3D_CUBE;
    mesh = mesh_get(shape, shape3d_detail(shape, detail));
    if (mesh == NULL) return;
    shape3d_rotation(transform[3], transform[4], transform[5], model);
    light[0] = light_world[0] * camera->right[0] + light_world[1] * camera->right[1] + light_world[2] * camera->right[2];
    light[1] = light_world[0] * camera->up[0] + light_world[1] * camera->up[1] + light_world[2] * camera->up[2];
    light[2] = light_world[0] * camera->back[0] + light_world[1] * camera->back[1] + light_world[2] * camera->back[2];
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
        if (vz < -near_plane) {
            mesh->screen[i * 2] = camera->center_x + vx * camera->focal / -vz;
            mesh->screen[i * 2 + 1] = camera->center_y - vy * camera->focal / -vz;
        }
    }
    vd_begin();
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
                float length, shade;
                if (va[2] >= -near_plane || vb[2] >= -near_plane || vc[2] >= -near_plane) continue;
                if (nx * va[0] + ny * va[1] + nz * va[2] >= 0.0f) continue;
                length = sqrtf(nx * nx + ny * ny + nz * nz);
                if (length < 0.000001f) continue;
                shade = (nx * light[0] + ny * light[1] + nz * light[2]) / length;
                shade = 0.35f + 0.65f * (shade > 0.0f ? shade : 0.0f);
                g_sorted[visible].depth = (va[2] + vb[2] + vc[2]) / 3.0f;
                g_sorted[visible].shade = shade;
                g_sorted[visible].index = i;
                visible++;
            }
            qsort(g_sorted, (size_t)visible, sizeof(sorted_t), compare_sorted);
            for (i = 0; i < visible; i++) {
                int t = g_sorted[i].index;
                float shade = g_sorted[i].shade;
                int a = mesh->triangles[t * 3], b = mesh->triangles[t * 3 + 1], c = mesh->triangles[t * 3 + 2];
                vd_triangle_flat(mesh->screen[a * 2], mesh->screen[a * 2 + 1], mesh->screen[b * 2], mesh->screen[b * 2 + 1],
                                 mesh->screen[c * 2], mesh->screen[c * 2 + 1],
                                 (int)((float)base_r * shade), (int)((float)base_g * shade), (int)((float)base_b * shade), 1.0f);
            }
        }
    }
    if (wireframe || selected) {
        int line_r = wireframe ? base_r : 255, line_g = wireframe ? base_g : 170, line_b = wireframe ? base_b : 40;
        float thickness = wireframe ? 1.2f : 1.3f;
        float alpha = wireframe ? 1.0f : 0.45f;
        for (i = 0; i < mesh->edge_count; i++) {
            int a = mesh->edges[i * 2], b = mesh->edges[i * 2 + 1];
            if (mesh->view[a * 3 + 2] >= -near_plane || mesh->view[b * 3 + 2] >= -near_plane) continue;
            vd_line(mesh->screen[a * 2], mesh->screen[a * 2 + 1], mesh->screen[b * 2], mesh->screen[b * 2 + 1],
                    thickness, line_r, line_g, line_b, alpha);
        }
    }
    vd_end();
}
