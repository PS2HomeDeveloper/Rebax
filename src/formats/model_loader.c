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
#include <strings.h>

#define CGLTF_IMPLEMENTATION
#include "cgltf/cgltf.h"
#include "ufbx/ufbx.h"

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

static unsigned char *read_file(const char *path, size_t *size) {
    FILE *file = fopen(path, "rb");
    unsigned char *data;
    long length;
    if (file == NULL) return NULL;
    fseek(file, 0, SEEK_END);
    length = ftell(file);
    fseek(file, 0, SEEK_SET);
    if (length <= 0) { fclose(file); return NULL; }
    data = (unsigned char *)malloc((size_t)length + 1);
    if (data == NULL) { fclose(file); return NULL; }
    if (fread(data, 1, (size_t)length, file) != (size_t)length) { free(data); fclose(file); return NULL; }
    fclose(file);
    data[length] = 0;
    *size = (size_t)length;
    return data;
}

static int resolve_index(int value, int count) {
    return value > 0 ? value - 1 : count + value;
}

static int load_obj(const char *path, soup_t *soup) {
    size_t size = 0;
    unsigned char *data = read_file(path, &size);
    float *positions = NULL, *coords = NULL;
    int position_count = 0, coord_count = 0, position_cap = 0, coord_cap = 0;
    char *line, *save = NULL;
    if (data == NULL) return 0;
    for (line = strtok_r((char *)data, "\n", &save); line != NULL; line = strtok_r(NULL, "\n", &save)) {
        while (*line == ' ' || *line == '\t') line++;
        if (line[0] == 'v' && line[1] == ' ') {
            float x, y, z;
            if (sscanf(line + 2, "%f %f %f", &x, &y, &z) == 3) {
                if (position_count == position_cap) {
                    position_cap = position_cap == 0 ? 1024 : position_cap * 2;
                    positions = (float *)realloc(positions, sizeof(float) * 3 * (size_t)position_cap);
                    if (positions == NULL) { free(data); return 0; }
                }
                positions[position_count * 3] = x; positions[position_count * 3 + 1] = y; positions[position_count * 3 + 2] = z;
                position_count++;
            }
        } else if (line[0] == 'v' && line[1] == 't' && line[2] == ' ') {
            float u, v = 0.0f;
            if (sscanf(line + 3, "%f %f", &u, &v) >= 1) {
                if (coord_count == coord_cap) {
                    coord_cap = coord_cap == 0 ? 1024 : coord_cap * 2;
                    coords = (float *)realloc(coords, sizeof(float) * 2 * (size_t)coord_cap);
                    if (coords == NULL) { free(positions); free(data); return 0; }
                }
                coords[coord_count * 2] = u; coords[coord_count * 2 + 1] = 1.0f - v;
                coord_count++;
            }
        } else if (line[0] == 'f' && line[1] == ' ') {
            int pi[64], ti[64], n = 0;
            char *cursor = line + 2;
            while (*cursor != '\0' && n < 64) {
                char *end;
                long a, b = 0;
                while (*cursor == ' ' || *cursor == '\t' || *cursor == '\r') cursor++;
                if (*cursor == '\0') break;
                a = strtol(cursor, &end, 10);
                if (end == cursor) break;
                cursor = end;
                ti[n] = 0;
                if (*cursor == '/') {
                    cursor++;
                    if (*cursor != '/') { b = strtol(cursor, &end, 10); if (end != cursor) { ti[n] = resolve_index((int)b, coord_count) + 1; cursor = end; } }
                    if (*cursor == '/') { cursor++; strtol(cursor, &end, 10); cursor = end; }
                }
                pi[n] = resolve_index((int)a, position_count);
                n++;
            }
            for (int k = 1; k + 1 < n; k++) {
                int idx[3] = { 0, k, k + 1 };
                float p[3][3], t[3][2];
                int ok = 1;
                for (int c = 0; c < 3; c++) {
                    int pv = pi[idx[c]], tv = ti[idx[c]] - 1;
                    if (pv < 0 || pv >= position_count) { ok = 0; break; }
                    memcpy(p[c], positions + pv * 3, sizeof(float) * 3);
                    if (tv >= 0 && tv < coord_count) memcpy(t[c], coords + tv * 2, sizeof(float) * 2);
                    else { t[c][0] = 0.0f; t[c][1] = 0.0f; }
                }
                if (ok && !soup_add(soup, p[0], p[1], p[2], t[0], t[1], t[2])) { free(positions); free(coords); free(data); return 0; }
            }
        }
    }
    free(positions);
    free(coords);
    free(data);
    return soup->count > 0;
}

static void transform_point(const float m[16], const float in[3], float out[3]) {
    out[0] = m[0] * in[0] + m[4] * in[1] + m[8] * in[2] + m[12];
    out[1] = m[1] * in[0] + m[5] * in[1] + m[9] * in[2] + m[13];
    out[2] = m[2] * in[0] + m[6] * in[1] + m[10] * in[2] + m[14];
}

static int load_gltf(const char *path, soup_t *soup) {
    cgltf_options options;
    cgltf_data *data = NULL;
    int ok = 0;
    memset(&options, 0, sizeof(options));
    if (cgltf_parse_file(&options, path, &data) != cgltf_result_success) return 0;
    if (cgltf_load_buffers(&options, data, path) != cgltf_result_success) { cgltf_free(data); return 0; }
    for (cgltf_size n = 0; n < data->nodes_count; n++) {
        const cgltf_node *node = &data->nodes[n];
        float world[16];
        if (node->mesh == NULL) continue;
        cgltf_node_transform_world(node, world);
        for (cgltf_size pi = 0; pi < node->mesh->primitives_count; pi++) {
            const cgltf_primitive *prim = &node->mesh->primitives[pi];
            const cgltf_accessor *position = NULL, *texcoord = NULL;
            cgltf_size count;
            if (prim->type != cgltf_primitive_type_triangles) continue;
            for (cgltf_size a = 0; a < prim->attributes_count; a++) {
                if (prim->attributes[a].type == cgltf_attribute_type_position && position == NULL) position = prim->attributes[a].data;
                if (prim->attributes[a].type == cgltf_attribute_type_texcoord && prim->attributes[a].index == 0) texcoord = prim->attributes[a].data;
            }
            if (position == NULL) continue;
            count = prim->indices != NULL ? prim->indices->count : position->count;
            for (cgltf_size i = 0; i + 2 < count; i += 3) {
                float p[3][3], t[3][2];
                int valid = 1;
                for (int c = 0; c < 3; c++) {
                    cgltf_size vi = prim->indices != NULL ? cgltf_accessor_read_index(prim->indices, i + (cgltf_size)c) : i + (cgltf_size)c;
                    float raw[3] = { 0, 0, 0 };
                    if (vi >= position->count || !cgltf_accessor_read_float(position, vi, raw, 3)) { valid = 0; break; }
                    transform_point(world, raw, p[c]);
                    t[c][0] = 0.0f; t[c][1] = 0.0f;
                    if (texcoord != NULL && vi < texcoord->count) cgltf_accessor_read_float(texcoord, vi, t[c], 2);
                }
                if (valid) {
                    if (!soup_add(soup, p[0], p[1], p[2], t[0], t[1], t[2])) { cgltf_free(data); return 0; }
                    ok = 1;
                }
            }
        }
    }
    cgltf_free(data);
    return ok;
}

static int load_fbx(const char *path, soup_t *soup) {
    ufbx_load_opts options;
    ufbx_error error;
    ufbx_scene *scene;
    int ok = 0;
    memset(&options, 0, sizeof(options));
    options.target_axes = ufbx_axes_right_handed_y_up;
    options.target_unit_meters = 1.0f;
    scene = ufbx_load_file(path, &options, &error);
    if (scene == NULL) return 0;
    for (size_t n = 0; n < scene->nodes.count; n++) {
        const ufbx_node *node = scene->nodes.data[n];
        const ufbx_mesh *mesh = node->mesh;
        uint32_t *corners;
        if (mesh == NULL) continue;
        corners = (uint32_t *)malloc(sizeof(uint32_t) * mesh->max_face_triangles * 3 + 12);
        if (corners == NULL) continue;
        for (size_t f = 0; f < mesh->num_faces; f++) {
            ufbx_face face = mesh->faces.data[f];
            uint32_t triangles = ufbx_triangulate_face(corners, mesh->max_face_triangles * 3, mesh, face);
            for (uint32_t k = 0; k < triangles; k++) {
                float p[3][3], t[3][2];
                for (int c = 0; c < 3; c++) {
                    uint32_t index = corners[k * 3 + (uint32_t)c];
                    ufbx_vec3 local = ufbx_get_vertex_vec3(&mesh->vertex_position, index);
                    ufbx_vec3 world = ufbx_transform_position(&node->geometry_to_world, local);
                    p[c][0] = (float)world.x; p[c][1] = (float)world.y; p[c][2] = (float)world.z;
                    t[c][0] = 0.0f; t[c][1] = 0.0f;
                    if (mesh->vertex_uv.exists) {
                        ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, index);
                        t[c][0] = (float)uv.x; t[c][1] = 1.0f - (float)uv.y;
                    }
                }
                if (!soup_add(soup, p[0], p[1], p[2], t[0], t[1], t[2])) { free(corners); ufbx_free_scene(scene); return 0; }
                ok = 1;
            }
        }
        free(corners);
    }
    ufbx_free_scene(scene);
    return ok;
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
    const char *dot = path != NULL ? strrchr(path, '.') : NULL;
    int ok = 0;
    if (dot == NULL) return NULL;
    memset(&soup, 0, sizeof(soup));
    if (strcasecmp(dot, ".obj") == 0) ok = load_obj(path, &soup);
    else if (strcasecmp(dot, ".gltf") == 0 || strcasecmp(dot, ".glb") == 0) ok = load_gltf(path, &soup);
    else if (strcasecmp(dot, ".fbx") == 0) ok = load_fbx(path, &soup);
    if (ok) model = build_model(&soup);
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

const model_data_t *model_loader_get(const char *path) {
    if (path == NULL || path[0] == '\0') return NULL;
    for (int i = 0; i < g_cache_count; i++)
        if (strcmp(g_cache[i].path, path) == 0) return g_cache[i].model;
    if (g_cache_count >= MODEL_CACHE_MAX) {
        model_loader_free(g_cache[0].model);
        memmove(&g_cache[0], &g_cache[1], sizeof(cache_entry_t) * (MODEL_CACHE_MAX - 1));
        g_cache_count--;
    }
    {
        model_data_t *model = model_loader_load(path);
        if (model == NULL) return NULL;
        snprintf(g_cache[g_cache_count].path, sizeof(g_cache[0].path), "%s", path);
        g_cache[g_cache_count].model = model;
        return g_cache[g_cache_count++].model;
    }
}

void model_loader_clear_cache(void) {
    for (int i = 0; i < g_cache_count; i++) model_loader_free(g_cache[i].model);
    g_cache_count = 0;
}
