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
#include <sys/stat.h>

#include "formats/model/model_flatten.h"
#include "formats/model/model_read.h"
#include "formats/model_loader.h"

#define MODEL_CACHE_MAX 8
#define MODEL_MAX_VERTICES 65535

typedef struct {
    float *pos;
    float *uv;
    int count;
    int capacity;
} soup_t;

typedef struct {
    float x, y, z;
    int corner;
} weld_item_t;

typedef struct {
    char path[512];
    model_data_t *model;
    long long stamp;
} cache_entry_t;

static cache_entry_t g_cache[MODEL_CACHE_MAX];
static int g_cache_count = 0;

static int soup_add(soup_t *soup, const float *p0, const float *p1, const float *p2,
                    const float *t0, const float *t1, const float *t2) {
    if (soup->count == soup->capacity) {
        int capacity = soup->capacity == 0 ? 256 : soup->capacity * 2;
        float *pos = (float *)realloc(soup->pos, sizeof(float) * 9 * (size_t)capacity);
        float *uv;
        if (pos == NULL) return 0;
        soup->pos = pos;
        uv = (float *)realloc(soup->uv, sizeof(float) * 6 * (size_t)capacity);
        if (uv == NULL) return 0;
        soup->uv = uv;
        soup->capacity = capacity;
    }
    memcpy(soup->pos + soup->count * 9, p0, sizeof(float) * 3);
    memcpy(soup->pos + soup->count * 9 + 3, p1, sizeof(float) * 3);
    memcpy(soup->pos + soup->count * 9 + 6, p2, sizeof(float) * 3);
    memcpy(soup->uv + soup->count * 6, t0, sizeof(float) * 2);
    memcpy(soup->uv + soup->count * 6 + 2, t1, sizeof(float) * 2);
    memcpy(soup->uv + soup->count * 6 + 4, t2, sizeof(float) * 2);
    soup->count++;
    return 1;
}

static void collect_primitive(void *user, int node, const model_mesh_t *mesh, const model_primitive_t *primitive, const float *positions, const float *normals) {
    static const float zero[2] = { 0.0f, 0.0f };
    soup_t *soup = (soup_t *)user;
    int i;
    (void)node;
    (void)mesh;
    (void)normals;
    for (i = 0; i + 2 < primitive->index_count; i += 3) {
        unsigned int a = primitive->indices[i], b = primitive->indices[i + 1], c = primitive->indices[i + 2];
        if (a >= (unsigned int)primitive->vertex_count || b >= (unsigned int)primitive->vertex_count || c >= (unsigned int)primitive->vertex_count) continue;
        soup_add(soup, positions + a * 3, positions + b * 3, positions + c * 3,
                 primitive->uv0 != NULL ? primitive->uv0 + a * 2 : zero,
                 primitive->uv0 != NULL ? primitive->uv0 + b * 2 : zero,
                 primitive->uv0 != NULL ? primitive->uv0 + c * 2 : zero);
    }
}

static int load_soup(const char *path, soup_t *soup) {
    model_report_t report;
    model_scene_t *scene;
    memset(&report, 0, sizeof(report));
    scene = model_read(path, &report);
    if (scene == NULL) return 0;
    model_flatten(scene, collect_primitive, soup);
    model_scene_free(scene);
    return soup->count > 0;
}

static int compare_weld(const void *a, const void *b) {
    const weld_item_t *x = (const weld_item_t *)a, *y = (const weld_item_t *)b;
    if (x->x != y->x) return x->x < y->x ? -1 : 1;
    if (x->y != y->y) return x->y < y->y ? -1 : 1;
    if (x->z != y->z) return x->z < y->z ? -1 : 1;
    return x->corner - y->corner;
}

static int compare_edge(const void *a, const void *b) {
    const unsigned short *x = (const unsigned short *)a, *y = (const unsigned short *)b;
    if (x[0] != y[0]) return x[0] < y[0] ? -1 : 1;
    if (x[1] != y[1]) return x[1] < y[1] ? -1 : 1;
    return 0;
}

static model_data_t *build_model(const soup_t *soup) {
    int corners = soup->count * 3;
    float min[3] = { 1e30f, 1e30f, 1e30f }, max[3] = { -1e30f, -1e30f, -1e30f }, extent, scale;
    weld_item_t *items;
    unsigned short *ids;
    model_data_t *model;
    int vertex_count = 0;
    int edge_total = 0;
    unsigned short *edge_pairs;
    for (int i = 0; i < corners; i++)
        for (int k = 0; k < 3; k++) {
            float v = soup->pos[i * 3 + k];
            if (v < min[k]) min[k] = v;
            if (v > max[k]) max[k] = v;
        }
    extent = max[0] - min[0];
    if (max[1] - min[1] > extent) extent = max[1] - min[1];
    if (max[2] - min[2] > extent) extent = max[2] - min[2];
    if (extent <= 0.0f) return NULL;
    scale = 1.0f / extent;
    items = (weld_item_t *)malloc(sizeof(weld_item_t) * (size_t)corners);
    ids = (unsigned short *)malloc(sizeof(unsigned short) * (size_t)corners);
    if (items == NULL || ids == NULL) { free(items); free(ids); return NULL; }
    for (int i = 0; i < corners; i++) {
        items[i].x = floorf((soup->pos[i * 3] - (min[0] + max[0]) * 0.5f) * scale * 100000.0f + 0.5f) / 100000.0f;
        items[i].y = floorf((soup->pos[i * 3 + 1] - (min[1] + max[1]) * 0.5f) * scale * 100000.0f + 0.5f) / 100000.0f;
        items[i].z = floorf((soup->pos[i * 3 + 2] - (min[2] + max[2]) * 0.5f) * scale * 100000.0f + 0.5f) / 100000.0f;
        items[i].corner = i;
    }
    qsort(items, (size_t)corners, sizeof(weld_item_t), compare_weld);
    for (int i = 0; i < corners; i++) {
        if (i > 0 && items[i].x == items[i - 1].x && items[i].y == items[i - 1].y && items[i].z == items[i - 1].z)
            ids[items[i].corner] = ids[items[i - 1].corner];
        else {
            if (vertex_count >= MODEL_MAX_VERTICES) { free(items); free(ids); return NULL; }
            ids[items[i].corner] = (unsigned short)vertex_count++;
        }
    }
    model = (model_data_t *)calloc(1, sizeof(model_data_t));
    if (model == NULL) { free(items); free(ids); return NULL; }
    model->vertices = (float *)malloc(sizeof(float) * 3 * (size_t)vertex_count);
    model->triangles = (unsigned short *)malloc(sizeof(unsigned short) * 3 * (size_t)soup->count);
    model->uvs = (float *)malloc(sizeof(float) * 6 * (size_t)soup->count);
    edge_pairs = (unsigned short *)malloc(sizeof(unsigned short) * 6 * (size_t)soup->count);
    if (model->vertices == NULL || model->triangles == NULL || model->uvs == NULL || edge_pairs == NULL) {
        free(model->vertices); free(model->triangles); free(model->uvs); free(edge_pairs); free(model); free(items); free(ids);
        return NULL;
    }
    for (int i = 0; i < corners; i++) {
        const weld_item_t *item = &items[i];
        model->vertices[ids[item->corner] * 3] = item->x;
        model->vertices[ids[item->corner] * 3 + 1] = item->y;
        model->vertices[ids[item->corner] * 3 + 2] = item->z;
    }
    model->vertex_count = vertex_count;
    for (int t = 0; t < soup->count; t++) {
        unsigned short a = ids[t * 3], b = ids[t * 3 + 1], c = ids[t * 3 + 2];
        if (a == b || b == c || a == c) continue;
        model->triangles[model->triangle_count * 3] = a;
        model->triangles[model->triangle_count * 3 + 1] = b;
        model->triangles[model->triangle_count * 3 + 2] = c;
        memcpy(model->uvs + model->triangle_count * 6, soup->uv + t * 6, sizeof(float) * 6);
        {
            unsigned short pairs[3][2] = { { a, b }, { b, c }, { c, a } };
            for (int e = 0; e < 3; e++) {
                edge_pairs[edge_total * 2] = pairs[e][0] < pairs[e][1] ? pairs[e][0] : pairs[e][1];
                edge_pairs[edge_total * 2 + 1] = pairs[e][0] < pairs[e][1] ? pairs[e][1] : pairs[e][0];
                edge_total++;
            }
        }
        model->triangle_count++;
    }
    free(items);
    free(ids);
    if (model->triangle_count == 0) { model_loader_free(model); free(edge_pairs); return NULL; }
    qsort(edge_pairs, (size_t)edge_total, sizeof(unsigned short) * 2, compare_edge);
    model->edges = (unsigned short *)malloc(sizeof(unsigned short) * 2 * (size_t)edge_total);
    if (model->edges == NULL) { model_loader_free(model); free(edge_pairs); return NULL; }
    for (int i = 0; i < edge_total; i++) {
        if (i > 0 && edge_pairs[i * 2] == edge_pairs[i * 2 - 2] && edge_pairs[i * 2 + 1] == edge_pairs[i * 2 - 1]) continue;
        model->edges[model->edge_count * 2] = edge_pairs[i * 2];
        model->edges[model->edge_count * 2 + 1] = edge_pairs[i * 2 + 1];
        model->edge_count++;
    }
    free(edge_pairs);
    return model;
}

model_data_t *model_loader_load(const char *path) {
    soup_t soup;
    model_data_t *model = NULL;
    if (path == NULL) return NULL;
    memset(&soup, 0, sizeof(soup));
    if (load_soup(path, &soup)) model = build_model(&soup);
    free(soup.pos);
    free(soup.uv);
    return model;
}

void model_loader_free(model_data_t *model) {
    if (model == NULL) return;
    free(model->vertices);
    free(model->triangles);
    free(model->uvs);
    free(model->edges);
    free(model);
}

static long long file_stamp(const char *path) {
    struct stat status;
    if (stat(path, &status) != 0) return 0;
    return (long long)status.st_mtime * 1000003LL + (long long)status.st_size;
}

const model_data_t *model_loader_get(const char *path) {
    if (path == NULL || path[0] == '\0') return NULL;
    for (int i = 0; i < g_cache_count; i++) {
        if (strcmp(g_cache[i].path, path) != 0) continue;
        if (g_cache[i].model == NULL) {
            long long stamp = file_stamp(path);
            if (stamp != g_cache[i].stamp) {
                g_cache[i].stamp = stamp;
                g_cache[i].model = model_loader_load(path);
            }
        }
        return g_cache[i].model;
    }
    if (g_cache_count >= MODEL_CACHE_MAX) {
        model_loader_free(g_cache[0].model);
        memmove(&g_cache[0], &g_cache[1], sizeof(cache_entry_t) * (MODEL_CACHE_MAX - 1));
        g_cache_count--;
    }
    snprintf(g_cache[g_cache_count].path, sizeof(g_cache[0].path), "%s", path);
    g_cache[g_cache_count].stamp = file_stamp(path);
    g_cache[g_cache_count].model = model_loader_load(path);
    return g_cache[g_cache_count++].model;
}

void model_loader_clear_cache(void) {
    for (int i = 0; i < g_cache_count; i++) model_loader_free(g_cache[i].model);
    g_cache_count = 0;
}
