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

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "formats/model/model_io.h"
#include "formats/model/model_read.h"

typedef struct {
    int mesh;
    int material;
    int vertex_capacity;
    int index_capacity;
    int vertex_count;
    int index_count;
    int *keys;
    int table_size;
    int *table;
    float *position;
    float *normal;
    float *uv;
    unsigned int *indices;
    int has_normal;
    int has_uv;
} builder_t;

typedef struct {
    float *items;
    int count;
    int capacity;
    int width;
} pool_t;

typedef struct {
    char name[MODEL_NAME_MAX];
    int material;
} material_entry_t;

typedef struct {
    model_scene_t *scene;
    model_report_t *report;
    char directory[MODEL_PATH_MAX];
    pool_t positions, normals, coords;
    builder_t *builders;
    int builder_count;
    material_entry_t *materials;
    int material_entry_count;
    int object_node;
    int object_mesh;
    char object_name[MODEL_NAME_MAX];
    int current_material;
    int current_object_started;
} reader_t;

static int pool_add(pool_t *pool, const float *values) {
    if (pool->count == pool->capacity) {
        int capacity = pool->capacity == 0 ? 1024 : pool->capacity * 2;
        float *grown = (float *)realloc(pool->items, sizeof(float) * (size_t)pool->width * (size_t)capacity);
        if (grown == NULL) return 0;
        pool->items = grown;
        pool->capacity = capacity;
    }
    memcpy(pool->items + pool->count * pool->width, values, sizeof(float) * (size_t)pool->width);
    pool->count++;
    return 1;
}

static unsigned int hash_key(const int *key) {
    unsigned int h = (unsigned int)key[0] * 73856093u ^ (unsigned int)key[1] * 19349663u ^ (unsigned int)key[2] * 83492791u;
    return h ^ (h >> 15);
}

static int builder_rehash(builder_t *b, int size) {
    int *table = (int *)malloc(sizeof(int) * (size_t)size);
    int i;
    if (table == NULL) return 0;
    for (i = 0; i < size; i++) table[i] = -1;
    for (i = 0; i < b->vertex_count; i++) {
        unsigned int slot = hash_key(b->keys + i * 3) & (unsigned int)(size - 1);
        while (table[slot] >= 0) slot = (slot + 1) & (unsigned int)(size - 1);
        table[slot] = i;
    }
    free(b->table);
    b->table = table;
    b->table_size = size;
    return 1;
}

static int builder_vertex(reader_t *r, builder_t *b, int pi, int ti, int ni) {
    int key[3], *found;
    unsigned int slot;
    key[0] = pi; key[1] = ti; key[2] = ni;
    if (b->table_size == 0 && !builder_rehash(b, 1024)) return -1;
    slot = hash_key(key) & (unsigned int)(b->table_size - 1);
    while ((found = &b->table[slot])[0] >= 0) {
        const int *other = b->keys + found[0] * 3;
        if (other[0] == pi && other[1] == ti && other[2] == ni) return found[0];
        slot = (slot + 1) & (unsigned int)(b->table_size - 1);
    }
    if (b->vertex_count == b->vertex_capacity) {
        int capacity = b->vertex_capacity == 0 ? 256 : b->vertex_capacity * 2;
        int *keys = (int *)realloc(b->keys, sizeof(int) * 3 * (size_t)capacity);
        float *position, *normal, *uv;
        if (keys == NULL) return -1;
        b->keys = keys;
        position = (float *)realloc(b->position, sizeof(float) * 3 * (size_t)capacity);
        if (position == NULL) return -1;
        b->position = position;
        normal = (float *)realloc(b->normal, sizeof(float) * 3 * (size_t)capacity);
        if (normal == NULL) return -1;
        b->normal = normal;
        uv = (float *)realloc(b->uv, sizeof(float) * 2 * (size_t)capacity);
        if (uv == NULL) return -1;
        b->uv = uv;
        b->vertex_capacity = capacity;
    }
    {
        int index = b->vertex_count++;
        memcpy(b->keys + index * 3, key, sizeof(key));
        memcpy(b->position + index * 3, r->positions.items + pi * 3, sizeof(float) * 3);
        if (ni >= 0) { memcpy(b->normal + index * 3, r->normals.items + ni * 3, sizeof(float) * 3); b->has_normal = 1; }
        else memset(b->normal + index * 3, 0, sizeof(float) * 3);
        if (ti >= 0) { b->uv[index * 2] = r->coords.items[ti * 2]; b->uv[index * 2 + 1] = 1.0f - r->coords.items[ti * 2 + 1]; b->has_uv = 1; }
        else { b->uv[index * 2] = 0.0f; b->uv[index * 2 + 1] = 0.0f; }
        b->table[slot] = index;
        if (b->vertex_count * 2 > b->table_size && !builder_rehash(b, b->table_size * 2)) return -1;
        return index;
    }
}

static builder_t *builder_get(reader_t *r, int mesh, int material) {
    builder_t *grown;
    int i;
    for (i = 0; i < r->builder_count; i++)
        if (r->builders[i].mesh == mesh && r->builders[i].material == material) return &r->builders[i];
    grown = (builder_t *)realloc(r->builders, sizeof(builder_t) * (size_t)(r->builder_count + 1));
    if (grown == NULL) return NULL;
    r->builders = grown;
    memset(&r->builders[r->builder_count], 0, sizeof(builder_t));
    r->builders[r->builder_count].mesh = mesh;
    r->builders[r->builder_count].material = material;
    return &r->builders[r->builder_count++];
}

static int add_index(builder_t *b, unsigned int value) {
    if (b->index_count == b->index_capacity) {
        int capacity = b->index_capacity == 0 ? 768 : b->index_capacity * 2;
        unsigned int *grown = (unsigned int *)realloc(b->indices, sizeof(unsigned int) * (size_t)capacity);
        if (grown == NULL) return 0;
        b->indices = grown;
        b->index_capacity = capacity;
    }
    b->indices[b->index_count++] = value;
    return 1;
}

static char *trim(char *text) {
    char *end;
    while (*text == ' ' || *text == '\t') text++;
    end = text + strlen(text);
    while (end > text && (end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t')) *--end = '\0';
    return text;
}

static int find_material(reader_t *r, const char *name) {
    int i;
    for (i = 0; i < r->material_entry_count; i++)
        if (strcmp(r->materials[i].name, name) == 0) return r->materials[i].material;
    return -1;
}

static int remember_material(reader_t *r, const char *name, int index) {
    material_entry_t *entry = (material_entry_t *)model_scene_grow((void **)&r->materials, &r->material_entry_count, sizeof(material_entry_t));
    if (entry == NULL) return 0;
    snprintf(entry->name, sizeof(entry->name), "%s", name);
    entry->material = index;
    return 1;
}

static int image_for(reader_t *r, const char *file) {
    char name[MODEL_NAME_MAX];
    const char *slash;
    char normalized[MODEL_PATH_MAX];
    int i;
    snprintf(normalized, sizeof(normalized), "%s", file);
    for (i = 0; normalized[i] != '\0'; i++) if (normalized[i] == '\\') normalized[i] = '/';
    for (i = 0; i < r->scene->image_count; i++)
        if (strcmp(r->scene->images[i].path, normalized) == 0) return i;
    slash = strrchr(normalized, '/');
    snprintf(name, sizeof(name), "%s", slash != NULL ? slash + 1 : normalized);
    return model_scene_add_image(r->scene, normalized, name);
}

static int is_number(const char *text) {
    char *end;
    if (text[0] == '\0') return 0;
    strtod(text, &end);
    return *end == '\0';
}

static void read_texture(reader_t *r, char *line, int slot, int material) {
    char *token, *save = NULL, file[MODEL_PATH_MAX];
    float scale[2] = { 1.0f, 1.0f }, offset[2] = { 0.0f, 0.0f };
    int clamp = 0;
    file[0] = '\0';
    for (token = strtok_r(line, " \t", &save); token != NULL; token = strtok_r(NULL, " \t", &save)) {
        if (token[0] == '-' && !is_number(token)) {
            int option = 0;
            if (strcmp(token, "-s") == 0) option = 1;
            else if (strcmp(token, "-o") == 0) option = 2;
            else if (strcmp(token, "-clamp") == 0) option = 3;
            else if (strcmp(token, "-bm") != 0 && strcmp(token, "-t") != 0 && strcmp(token, "-mm") != 0 && strcmp(token, "-blendu") != 0 &&
                     strcmp(token, "-blendv") != 0 && strcmp(token, "-cc") != 0 && strcmp(token, "-imfchan") != 0 && strcmp(token, "-texres") != 0) option = 0;
            {
                int taken = 0;
                char *arg;
                char *peek_save = save;
                while ((arg = strtok_r(NULL, " \t", &save)) != NULL) {
                    if (!is_number(arg) && strcmp(arg, "on") != 0 && strcmp(arg, "off") != 0) { save = peek_save; break; }
                    if (option == 1 && taken < 2) scale[taken] = (float)atof(arg);
                    if (option == 2 && taken < 2) offset[taken] = (float)atof(arg);
                    if (option == 3) clamp = strcmp(arg, "on") == 0;
                    taken++;
                    peek_save = save;
                }
            }
            continue;
        }
        if (file[0] != '\0') strncat(file, " ", sizeof(file) - strlen(file) - 1);
        strncat(file, token, sizeof(file) - strlen(file) - 1);
    }
    if (file[0] == '\0') return;
    {
        model_texture_t *tex = &r->scene->materials[material].slots[slot];
        tex->image = image_for(r, file);
        tex->scale[0] = scale[0];
        tex->scale[1] = scale[1];
        tex->offset[0] = offset[0];
        tex->offset[1] = offset[1];
        tex->repeat_u = tex->repeat_v = clamp ? 0 : 1;
    }
}

static void read_mtl(reader_t *r, const char *file) {
    char path[MODEL_PATH_MAX];
    size_t size = 0;
    unsigned char *data;
    char *line, *save = NULL;
    int current = -1;
    model_io_join(r->directory, file, path, sizeof(path));
    data = model_io_read(path, &size);
    if (data == NULL) {
        model_report_add(r->report, "Material file '%s' was not found", file);
        return;
    }
    for (line = strtok_r((char *)data, "\n", &save); line != NULL; line = strtok_r(NULL, "\n", &save)) {
        char *text = trim(line);
        model_material_t *m = current >= 0 ? &r->scene->materials[current] : NULL;
        if (strncmp(text, "newmtl", 6) == 0 && isspace((unsigned char)text[6])) {
            char *name = trim(text + 6);
            current = model_scene_add_material(r->scene, name);
            if (current >= 0) remember_material(r, name, current);
        } else if (m == NULL) {
            continue;
        } else if (strncmp(text, "Kd ", 3) == 0) {
            float c[3];
            if (sscanf(text + 3, "%f %f %f", &c[0], &c[1], &c[2]) == 3) { m->base_color[0] = c[0]; m->base_color[1] = c[1]; m->base_color[2] = c[2]; }
        } else if (strncmp(text, "Ke ", 3) == 0) {
            sscanf(text + 3, "%f %f %f", &m->emissive[0], &m->emissive[1], &m->emissive[2]);
        } else if (strncmp(text, "d ", 2) == 0) {
            float d;
            if (sscanf(text + 2, "%f", &d) == 1) { m->base_color[3] = d; if (d < 0.999f) m->alpha_mode = MODEL_ALPHA_BLEND; }
        } else if (strncmp(text, "Tr ", 3) == 0) {
            float t;
            if (sscanf(text + 3, "%f", &t) == 1) { m->base_color[3] = 1.0f - t; if (t > 0.001f) m->alpha_mode = MODEL_ALPHA_BLEND; }
        } else if (strncmp(text, "Ns ", 3) == 0) {
            float ns;
            if (sscanf(text + 3, "%f", &ns) == 1) m->roughness = sqrtf(2.0f / (ns + 2.0f));
        } else if (strncmp(text, "map_Kd ", 7) == 0) {
            read_texture(r, text + 7, MODEL_SLOT_BASE, current);
        } else if (strncmp(text, "map_Bump ", 9) == 0 || strncmp(text, "map_bump ", 9) == 0) {
            read_texture(r, text + 9, MODEL_SLOT_NORMAL, current);
        } else if (strncmp(text, "bump ", 5) == 0 || strncmp(text, "norm ", 5) == 0) {
            read_texture(r, text + 5, MODEL_SLOT_NORMAL, current);
        } else if (strncmp(text, "map_Ke ", 7) == 0) {
            read_texture(r, text + 7, MODEL_SLOT_EMISSIVE, current);
        }
    }
    free(data);
}

static void start_object(reader_t *r, const char *name) {
    snprintf(r->object_name, sizeof(r->object_name), "%s", name);
    r->object_node = -1;
    r->object_mesh = -1;
}

static int ensure_object(reader_t *r) {
    if (r->object_mesh >= 0) return 1;
    r->object_mesh = model_scene_add_mesh(r->scene, r->object_name);
    r->object_node = model_scene_add_node(r->scene, r->object_name, -1);
    if (r->object_mesh < 0 || r->object_node < 0) return 0;
    r->scene->nodes[r->object_node].mesh = r->object_mesh;
    return 1;
}

static int resolve(int value, int count) {
    return value > 0 ? value - 1 : count + value;
}

static int read_face(reader_t *r, char *text) {
    int pi[64], ti[64], ni[64], n = 0, k;
    char *cursor = text;
    builder_t *b;
    if (!ensure_object(r)) return 0;
    while (*cursor != '\0' && n < 64) {
        char *end;
        long a;
        while (*cursor == ' ' || *cursor == '\t') cursor++;
        if (*cursor == '\0') break;
        a = strtol(cursor, &end, 10);
        if (end == cursor) break;
        cursor = end;
        ti[n] = -1;
        ni[n] = -1;
        if (*cursor == '/') {
            cursor++;
            if (*cursor != '/') {
                long b2 = strtol(cursor, &end, 10);
                if (end != cursor) { ti[n] = resolve((int)b2, r->coords.count); cursor = end; }
            }
            if (*cursor == '/') {
                long c;
                cursor++;
                c = strtol(cursor, &end, 10);
                if (end != cursor) { ni[n] = resolve((int)c, r->normals.count); cursor = end; }
            }
        }
        pi[n] = resolve((int)a, r->positions.count);
        if (pi[n] < 0 || pi[n] >= r->positions.count) return 1;
        if (ti[n] < 0 || ti[n] >= r->coords.count) ti[n] = -1;
        if (ni[n] < 0 || ni[n] >= r->normals.count) ni[n] = -1;
        n++;
    }
    b = builder_get(r, r->object_mesh, r->current_material);
    if (b == NULL) return 0;
    for (k = 1; k + 1 < n; k++) {
        int corner[3] = { 0, k, k + 1 }, c;
        for (c = 0; c < 3; c++) {
            int v = builder_vertex(r, b, pi[corner[c]], ti[corner[c]], ni[corner[c]]);
            if (v < 0 || !add_index(b, (unsigned int)v)) return 0;
        }
    }
    return 1;
}

static void finish(reader_t *r) {
    int i;
    for (i = 0; i < r->builder_count; i++) {
        builder_t *b = &r->builders[i];
        model_primitive_t *p = model_scene_add_primitive(&r->scene->meshes[b->mesh]);
        if (p == NULL) continue;
        p->material = b->material;
        p->vertex_count = b->vertex_count;
        p->index_count = b->index_count;
        p->position = b->position;
        p->indices = b->indices;
        if (b->has_normal) p->normal = b->normal; else free(b->normal);
        if (b->has_uv) p->uv0 = b->uv; else free(b->uv);
        free(b->keys);
        free(b->table);
    }
    free(r->builders);
}

model_scene_t *model_read_obj(const char *path, model_report_t *report) {
    reader_t r;
    size_t size = 0;
    unsigned char *data = model_io_read(path, &size);
    char *line, *save = NULL;
    const char *slash;
    if (data == NULL) return NULL;
    memset(&r, 0, sizeof(r));
    r.scene = model_scene_create();
    r.report = report;
    r.positions.width = 3;
    r.normals.width = 3;
    r.coords.width = 2;
    r.current_material = -1;
    model_io_directory(path, r.directory, sizeof(r.directory));
    slash = strrchr(path, '/');
    if (slash == NULL) slash = strrchr(path, '\\');
    snprintf(r.scene->source_name, sizeof(r.scene->source_name), "%s", slash != NULL ? slash + 1 : path);
    {
        char *dot = strrchr(r.scene->source_name, '.');
        if (dot != NULL) *dot = '\0';
    }
    start_object(&r, r.scene->source_name);
    for (line = strtok_r((char *)data, "\n", &save); line != NULL; line = strtok_r(NULL, "\n", &save)) {
        char *text = trim(line);
        if (text[0] == 'v' && text[1] == ' ') {
            float v[3];
            if (sscanf(text + 2, "%f %f %f", &v[0], &v[1], &v[2]) == 3) pool_add(&r.positions, v);
        } else if (text[0] == 'v' && text[1] == 'n' && text[2] == ' ') {
            float v[3];
            if (sscanf(text + 3, "%f %f %f", &v[0], &v[1], &v[2]) == 3) pool_add(&r.normals, v);
        } else if (text[0] == 'v' && text[1] == 't' && text[2] == ' ') {
            float v[2] = { 0.0f, 0.0f };
            if (sscanf(text + 3, "%f %f", &v[0], &v[1]) >= 1) pool_add(&r.coords, v);
        } else if (text[0] == 'f' && text[1] == ' ') {
            read_face(&r, text + 2);
        } else if ((text[0] == 'o' || text[0] == 'g') && text[1] == ' ') {
            start_object(&r, trim(text + 2));
        } else if (strncmp(text, "usemtl ", 7) == 0) {
            char *name = trim(text + 7);
            int index = find_material(&r, name);
            if (index < 0) {
                index = model_scene_add_material(r.scene, name);
                if (index >= 0) remember_material(&r, name, index);
                model_report_add(report, "Material '%s' has no description, default values used", name);
            }
            r.current_material = index;
        } else if (strncmp(text, "mtllib ", 7) == 0) {
            read_mtl(&r, trim(text + 7));
        }
    }
    free(data);
    free(r.positions.items);
    free(r.normals.items);
    free(r.coords.items);
    free(r.materials);
    finish(&r);
    if (r.scene->mesh_count == 0) {
        model_scene_free(r.scene);
        return NULL;
    }
    return r.scene;
}
