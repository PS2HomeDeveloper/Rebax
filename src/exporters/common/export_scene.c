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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include "scene/transform3d.h"
#include "project/current_project.h"
#include "exporters/common/export_internal.h"
#include "exporters/common/node_source.h"
#include "formats/model_loader.h"
#include "project/current_project.h"

#define MAX_USED_TYPES EXPORT_MAX_USED_TYPES
#define MAX_IMAGE_PATHS EXPORT_MAX_IMAGE_PATHS
#define MAX_PROPS_PER_NODE EXPORT_MAX_PROPS_PER_NODE
#define MAX_NODES_PER_SCENE EXPORT_MAX_NODES_PER_SCENE
typedef export_rscene_kv_t rscene_kv_t;
typedef export_rscene_node_t rscene_node_t;

static void add_unique(char list[][64], int *count, int max, const char *value) {
    for (int i = 0; i < *count; i++) {
        if (strcmp(list[i], value) == 0) return;
    }
    if (*count >= max) return;
    strncpy(list[*count], value, 63);
    list[*count][63] = '\0';
    (*count)++;
}

const char *export_public_path(const char *path) {
    if (path == NULL) return "";
    const char *root = current_project_get_path();
    if (root != NULL && root[0] != '\0') {
        size_t length = strlen(root);
        if (strncmp(path, root, length) == 0 && (path[length] == '/' || path[length] == '\\')) {
            return path + length + 1;
        }
    }
    return path;
}

static void project_relative_asset(const char *value, char *out, size_t cap) {
    const char *start = value;
    const char *project = current_project_get_path();
    size_t project_length = project != NULL ? strlen(project) : 0;
    while (project_length > 1 && project[project_length - 1] == '/') project_length--;
    if (project_length > 0 && strncmp(value, project, project_length) == 0 && value[project_length] == '/') start = value + project_length + 1;
    else {
        const char *marker = strstr(value, "/assets/");
        if (marker != NULL) start = marker + 1;
    }
    snprintf(out, cap, "%s", start);
    for (char *c = out; *c != '\0'; c++) if (*c == '\\') *c = '/';
}

void export_scene_add_image_path(const char *value) {
    export_scene_add_image_path_with_raw(value, 0, 0, 0);
}

void export_scene_add_image_path_with_raw(const char *value, int raw_width,
                                          int raw_height, int raw_format) {
    if (value == NULL || value[0] == '\0') return;
    for (int i = 0; i < g_image_paths_count; i++) {
        if (strcmp(g_image_paths[i], value) != 0) continue;
        if (raw_width > 0 && raw_height > 0) {
            g_image_specs[i].raw_width = raw_width;
            g_image_specs[i].raw_height = raw_height;
            g_image_specs[i].raw_format = raw_format;
        }
        return;
    }
    if (g_image_paths_count >= MAX_IMAGE_PATHS) return;
    strncpy(g_image_paths[g_image_paths_count], value, 1023);
    g_image_paths[g_image_paths_count][1023] = '\0';
    strncpy(g_image_specs[g_image_paths_count].path, value,
            sizeof(g_image_specs[g_image_paths_count].path) - 1);
    g_image_specs[g_image_paths_count].path[
        sizeof(g_image_specs[g_image_paths_count].path) - 1] = '\0';
    g_image_specs[g_image_paths_count].raw_width = raw_width;
    g_image_specs[g_image_paths_count].raw_height = raw_height;
    g_image_specs[g_image_paths_count].raw_format = raw_format;
    g_image_paths_count++;
}

char *export_read_whole_file(const char *path, long *out_size) {
    FILE *f = fopen(path, "rb");
    if (f == NULL) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0) { fclose(f); return NULL; }

    char *buf = malloc((size_t)size + 1);
    if (buf == NULL) { fclose(f); return NULL; }

    size_t read_bytes = fread(buf, 1, (size_t)size, f);
    fclose(f);
    buf[read_bytes] = '\0';
    if (out_size) *out_size = (long)read_bytes;
    return buf;
}

void export_scene_walk_rscene_files(const char *dir_path, void (*on_file)(const char *path)) {
    DIR *dir = opendir(dir_path);
    if (dir == NULL) return;

    char (*names)[256] = (char (*)[256])malloc(256 * 256);
    if (names == NULL) { closedir(dir); return; }
    size_t count = 0;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL && count < 256) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        strncpy(names[count], entry->d_name, sizeof(names[count]) - 1);
        names[count][sizeof(names[count]) - 1] = '\0';
        count++;
    }
    closedir(dir);

    for (size_t i = 1; i < count; i++) {
        char key[256];
        memcpy(key, names[i], sizeof(key));
        size_t j = i;
        while (j > 0 && strcmp(key, names[j - 1]) < 0) {
            memcpy(names[j], names[j - 1], sizeof(names[j]));
            j--;
        }
        memcpy(names[j], key, sizeof(names[j]));
    }

    for (size_t i = 0; i < count; i++) {
        char full_path[1536];
        snprintf(full_path, sizeof(full_path), "%s/%s", dir_path, names[i]);
        struct stat st;
        if (stat(full_path, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            export_scene_walk_rscene_files(full_path, on_file);
        } else {
            size_t len = strlen(names[i]);
            if (len > 7 && strcmp(names[i] + len - 7, ".rscene") == 0) {
                on_file(full_path);
            }
        }
    }
    free(names);
}

#include "nodes/node_registry.h"
#include "stb/image.h"

export_rscene_node_t g_parsed_nodes[EXPORT_MAX_NODES_PER_SCENE];
int g_parsed_node_count = 0;

static void parse_rscene_content(char *content) {
    g_parsed_node_count = 0;
    rscene_node_t *cur = NULL;

    char *save = NULL;
    char *line = strtok_r(content, "\n", &save);
    while (line != NULL) {
        if (strncmp(line, "[node ", 6) == 0) {
            if (g_parsed_node_count < MAX_NODES_PER_SCENE) {
                cur = &g_parsed_nodes[g_parsed_node_count++];
                cur->type[0] = '\0';
                cur->name[0] = '\0';
                cur->prop_count = 0;
                cur->parent = -1;
            } else {
                cur = NULL;
            }
        } else if (cur != NULL) {
            if (strncmp(line, "type=", 5) == 0) {
                strncpy(cur->type, line + 5, sizeof(cur->type) - 1);
            } else if (strncmp(line, "parent=", 7) == 0) {
                cur->parent = atoi(line + 7);
            } else if (strncmp(line, "name=", 5) == 0) {
                strncpy(cur->name, line + 5, sizeof(cur->name) - 1);
            } else if (strncmp(line, "prop:", 5) == 0) {
                const char *eq = strchr(line + 5, '=');
                if (eq != NULL && cur->prop_count < MAX_PROPS_PER_NODE) {
                    rscene_kv_t *kv = &cur->props[cur->prop_count++];
                    size_t key_len = (size_t)(eq - (line + 5));
                    if (key_len >= sizeof(kv->key)) key_len = sizeof(kv->key) - 1;
                    memcpy(kv->key, line + 5, key_len);
                    kv->key[key_len] = '\0';
                    strncpy(kv->value, eq + 1, sizeof(kv->value) - 1);
                    kv->value[sizeof(kv->value) - 1] = '\0';
                }
            }
        }
        line = strtok_r(NULL, "\n", &save);
    }
}

static const rscene_kv_t *find_prop(const rscene_node_t *node, const char *key) {
    for (int i = 0; i < node->prop_count; i++) {
        if (strcmp(node->props[i].key, key) == 0) return &node->props[i];
    }
    return NULL;
}

static float local_value(const rscene_node_t *node, const char *key, float fallback) {
    const rscene_kv_t *kv = find_prop(node, key);
    return kv != NULL ? (float)atof(kv->value) : fallback;
}

static int has_transform(const rscene_node_t *node) {
    const node_registry_entry_t *entry = NULL;
    for (int i = 0; i < node_registry_count(); i++) {
        const node_registry_entry_t *e = node_registry_get_by_index(i);
        if (e != NULL && strcmp(e->name, node->type) == 0) { entry = e; break; }
    }
    if (entry == NULL) return 0;
    int pos_x = 0, rotation = 0, pos_z = 0;
    for (int p = 0; p < entry->property_count; p++) {
        if (strcmp(entry->properties[p].name, "Position X") == 0) pos_x = 1;
        else if (strcmp(entry->properties[p].name, "Rotation") == 0) rotation = 1;
        else if (strcmp(entry->properties[p].name, "Position Z") == 0) pos_z = 1;
    }
    return pos_x && rotation && !pos_z;
}

static int has_transform_3d(const rscene_node_t *node) {
    const node_registry_entry_t *entry = NULL;
    for (int i = 0; i < node_registry_count(); i++) {
        const node_registry_entry_t *e = node_registry_get_by_index(i);
        if (e != NULL && strcmp(e->name, node->type) == 0) { entry = e; break; }
    }
    if (entry == NULL || entry->property_count < 9) return 0;
    return strcmp(entry->properties[0].name, "Position X") == 0 && strcmp(entry->properties[2].name, "Position Z") == 0 &&
           strcmp(entry->properties[3].name, "Rotation X") == 0 && strcmp(entry->properties[8].name, "Scale Z") == 0;
}

static void load_transform_3d(const rscene_node_t *node, float t[9]) {
    static const char *names[9] = {"Position X", "Position Y", "Position Z", "Rotation X", "Rotation Y", "Rotation Z", "Scale X", "Scale Y", "Scale Z"};
    for (int i = 0; i < 9; i++) t[i] = local_value(node, names[i], i >= 6 ? 1.0f : 0.0f);
}

static void world_transform_3d(int index, float out[9]) {
    const rscene_node_t *node = &g_parsed_nodes[index];
    load_transform_3d(node, out);
    int guard = 0, parent = node->parent;
    while (parent >= 0 && parent < g_parsed_node_count && guard++ < 64) {
        const rscene_node_t *up = &g_parsed_nodes[parent];
        if (has_transform_3d(up)) {
            float u[9];
            load_transform_3d(up, u);
            transform3d_to_world(u, out);
        }
        parent = up->parent;
    }
}

static void world_transform(int index, float *x, float *y, float *rot, float *sx, float *sy) {
    const rscene_node_t *node = &g_parsed_nodes[index];
    *x = local_value(node, "Position X", 0.0f);
    *y = local_value(node, "Position Y", 0.0f);
    *rot = local_value(node, "Rotation", 0.0f);
    *sx = local_value(node, "Scale X", 1.0f);
    *sy = local_value(node, "Scale Y", 1.0f);
    int guard = 0, parent = node->parent;
    while (parent >= 0 && parent < g_parsed_node_count && guard++ < 64) {
        const rscene_node_t *up = &g_parsed_nodes[parent];
        if (has_transform(up)) {
            float c = cosf(local_value(up, "Rotation", 0.0f)), s = sinf(local_value(up, "Rotation", 0.0f));
            float usx = local_value(up, "Scale X", 1.0f), usy = local_value(up, "Scale Y", 1.0f);
            float px = *x * usx, py = *y * usy;
            *x = local_value(up, "Position X", 0.0f) + px * c - py * s;
            *y = local_value(up, "Position Y", 0.0f) + px * s + py * c;
            *rot += local_value(up, "Rotation", 0.0f);
            *sx *= usx;
            *sy *= usy;
        }
        parent = up->parent;
    }
}

static const node_registry_entry_t *find_registry_entry_by_name(const char *name) {
    int count = node_registry_count();
    for (int i = 0; i < count; i++) {
        const node_registry_entry_t *entry = node_registry_get_by_index(i);
        if (entry != NULL && strcmp(entry->name, name) == 0) return entry;
    }
    return NULL;
}


static void lower_symbol(const char *text, char *out, size_t out_size) {
    size_t n = 0;
    for (; text[n] != '\0' && n + 1 < out_size; n++) {
        unsigned char c = (unsigned char)text[n];
        out[n] = isalnum(c) ? (char)tolower(c) : '_';
    }
    out[n] = '\0';
}

static void identifier_from(const char *text, char *out, size_t out_size) {
    size_t n = 0;
    for (; text[n] != '\0' && n + 2 < out_size; n++) {
        unsigned char c = (unsigned char)text[n];
        out[n] = (isalnum(c) || c == '_') ? (char)c : '_';
    }
    out[n] = '\0';
    if (n == 0 || isdigit((unsigned char)out[0])) {
        memmove(out + 1, out, n + 1);
        out[0] = '_';
    }
}

static FILE *g_scene_source = NULL;
static FILE *g_scene_header = NULL;
static char g_scene_names[256][128];
static char g_scene_raw_names[256][128];
static int g_scene_name_count = 0;
static int g_scene_total = 0;
static char g_header_types[EXPORT_MAX_USED_TYPES][64];
static int g_header_type_count = 0;

static void write_initializer_value(FILE *f, const node_property_t *prop, const char *value) {
    switch (prop->type) {
        case NODE_PROPERTY_TYPE_FLOAT: {
            float v = value != NULL ? (float)atof(value) : prop->default_value.f;
            fprintf(f, "%.6ff", v);
            break;
        }
        case NODE_PROPERTY_TYPE_INT:
            fprintf(f, "%d", value != NULL ? atoi(value) : prop->default_value.i);
            break;
        case NODE_PROPERTY_TYPE_STRING: {
            const char *s = value != NULL ? value : (prop->default_value.s != NULL ? prop->default_value.s : "");
            fputc('"', f);
            for (const char *p = export_public_path(s); *p != '\0'; p++) {
                if (*p == '"' || *p == '\\') fputc('\\', f);
                fputc(*p, f);
            }
            fputc('"', f);
            break;
        }
    }
}

static int write_model_arrays(FILE *f, const char *ident, const char *path) {
    const model_data_t *model = model_loader_get(path);
    if (model == NULL || model->vertex_count <= 0 || model->triangle_count <= 0) {
        log_pushf("[exporter] WARNING: model '%s' could not be read - the shape is exported as a cube.", path);
        return 0;
    }
    fprintf(f, "static const float %s_vertices[] = {", ident);
    for (int i = 0; i < model->vertex_count * 3; i++) fprintf(f, "%s%.6ff", i % 9 == 0 ? "\n    " : " ", (double)model->vertices[i]), fputc(',', f);
    fprintf(f, "\n};\nstatic const unsigned short %s_triangles[] = {", ident);
    for (int i = 0; i < model->triangle_count * 3; i++) fprintf(f, "%s%d,", i % 12 == 0 ? "\n    " : " ", (int)model->triangles[i]);
    fprintf(f, "\n};\nstatic const unsigned short %s_edges[] = {", ident);
    for (int i = 0; i < model->edge_count * 2; i++) fprintf(f, "%s%d,", i % 12 == 0 ? "\n    " : " ", (int)model->edges[i]);
    if (model->edge_count == 0) fputs(" 0", f);
    fprintf(f, "\n};\nstatic const float %s_uvs[] = {", ident);
    for (int i = 0; i < model->triangle_count * 6; i++) fprintf(f, "%s%.5ff,", i % 12 == 0 ? "\n    " : " ", (double)(model->uvs != NULL ? model->uvs[i] : 0.0f));
    fprintf(f, "\n};\nstatic const rebax_model_t %s_model = { %d, %d, %d, %s_vertices, %s_triangles, %s_edges, %s_uvs };\n",
            ident, model->vertex_count, model->triangle_count, model->edge_count, ident, ident, ident, ident);
    return 1;
}

static void remember_header_type(const char *type_name) {
    for (int i = 0; i < g_header_type_count; i++)
        if (strcmp(g_header_types[i], type_name) == 0) return;
    if (g_header_type_count >= EXPORT_MAX_USED_TYPES) return;
    snprintf(g_header_types[g_header_type_count++], 64, "%s", type_name);
}

static void generate_scene(const char *path) {
    if (g_scene_source == NULL || g_scene_header == NULL) return;

    long size = 0;
    char *content = export_read_whole_file(path, &size);
    if (content == NULL) {
        log_pushf("[exporter] WARNING: could not read scene file: %s", path);
        return;
    }

    const char *slash = strrchr(path, '/');
    const char *base = (slash != NULL) ? slash + 1 : path;
    char raw_name[128], scene_id[128];
    snprintf(raw_name, sizeof(raw_name), "%s", base);
    char *dot = strrchr(raw_name, '.');
    if (dot != NULL) *dot = '\0';
    identifier_from(raw_name, scene_id, sizeof(scene_id));
    for (int i = 0; i < g_scene_name_count; i++) {
        if (strcmp(g_scene_names[i], scene_id) == 0) {
            log_pushf("[exporter] WARNING: scene name '%s' is used twice - the second one was skipped.", raw_name);
            free(content);
            return;
        }
    }
    if (g_scene_name_count < 256) {
        snprintf(g_scene_raw_names[g_scene_name_count], 128, "%s", raw_name);
        snprintf(g_scene_names[g_scene_name_count++], 128, "%s", scene_id);
    }

    parse_rscene_content(content);

    int valid[MAX_NODES_PER_SCENE];
    char var_names[MAX_NODES_PER_SCENE][192];
    char type_symbols[MAX_NODES_PER_SCENE][64];
    int valid_count = 0;

    for (int i = 0; i < g_parsed_node_count; i++) {
        rscene_node_t *node = &g_parsed_nodes[i];
        const node_registry_entry_t *entry = find_registry_entry_by_name(node->type);
        if (entry == NULL) {
            log_pushf("[exporter] WARNING: node type '%s' in scene '%s' is not known - skipped.", node->type, raw_name);
            continue;
        }
        add_unique(g_used_types, &g_used_types_count, MAX_USED_TYPES, node->type);
        remember_header_type(node->type);

        char path_text[512];
        snprintf(path_text, sizeof(path_text), "%s", node->name);
        for (int up = node->parent, guard = 0; up >= 0 && up < g_parsed_node_count && guard < 64; up = g_parsed_nodes[up].parent, guard++) {
            char joined[512];
            snprintf(joined, sizeof(joined), "%s_%s", g_parsed_nodes[up].name, path_text);
            snprintf(path_text, sizeof(path_text), "%s", joined);
        }
        char full[640], ident[192];
        snprintf(full, sizeof(full), "%s_%s", scene_id, path_text);
        identifier_from(full, ident, sizeof(ident));
        int clash = 0;
        for (int v = 0; v < valid_count; v++) if (strcmp(var_names[v], ident) == 0) clash++;
        if (clash > 0) {
            char suffixed[192];
            snprintf(suffixed, sizeof(suffixed), "%.180s_%d", ident, clash + 1);
            snprintf(ident, sizeof(ident), "%s", suffixed);
        }
        snprintf(var_names[valid_count], sizeof(var_names[0]), "%s", ident);
        lower_symbol(node->type, type_symbols[valid_count], sizeof(type_symbols[0]));
        valid[valid_count++] = i;
    }

    fprintf(g_scene_source, "/* scene: %s */\n", raw_name);
    fprintf(g_scene_header, "/* scene: %s */\n", raw_name);
    for (int v = 0; v < valid_count; v++) {
        int i = valid[v];
        rscene_node_t *node = &g_parsed_nodes[i];
        const node_registry_entry_t *entry = find_registry_entry_by_name(node->type);
        int model_written = 0;
        for (int p = 0; p < entry->property_count; p++) {
            const rscene_kv_t *model_kv;
            if (entry->properties[p].is_asset_path != 2 || !node_source_is_modern()) continue;
            model_kv = find_prop(node, entry->properties[p].name);
            if (model_kv != NULL && model_kv->value[0] != '\0') model_written = write_model_arrays(g_scene_source, var_names[v], model_kv->value);
        }
        fprintf(g_scene_header, "extern %s_instance_t %s;\n", type_symbols[v], var_names[v]);
        fprintf(g_scene_source, "%s_instance_t %s = {", type_symbols[v], var_names[v]);
        if (entry->property_count == 0) {
            fputs(" 0 };\n", g_scene_source);
            continue;
        }
        fputc('\n', g_scene_source);
        for (int p = 0; p < entry->property_count; p++) {
            const node_property_t *prop = &entry->properties[p];
            const rscene_kv_t *kv = find_prop(node, prop->name);
            char baked[64];
            const char *value = kv != NULL ? kv->value : NULL;
            if (prop->type == NODE_PROPERTY_TYPE_FLOAT && node->parent >= 0 && has_transform_3d(node)) {
                static const char *names3[9] = {"Position X", "Position Y", "Position Z", "Rotation X", "Rotation Y", "Rotation Z", "Scale X", "Scale Y", "Scale Z"};
                float w3[9];
                world_transform_3d(i, w3);
                for (int k = 0; k < 9; k++) {
                    if (strcmp(prop->name, names3[k]) == 0) { snprintf(baked, sizeof(baked), "%.6f", (double)w3[k]); value = baked; break; }
                }
            }
            if (prop->type == NODE_PROPERTY_TYPE_FLOAT && node->parent >= 0 && has_transform(node)) {
                float wx, wy, wr, wsx, wsy, wv = 0.0f;
                int is_transform = 1;
                world_transform(i, &wx, &wy, &wr, &wsx, &wsy);
                if (strcmp(prop->name, "Position X") == 0) wv = wx;
                else if (strcmp(prop->name, "Position Y") == 0) wv = wy;
                else if (strcmp(prop->name, "Rotation") == 0) wv = wr;
                else if (strcmp(prop->name, "Scale X") == 0) wv = wsx;
                else if (strcmp(prop->name, "Scale Y") == 0) wv = wsy;
                else is_transform = 0;
                if (is_transform) { snprintf(baked, sizeof(baked), "%.6f", (double)wv); value = baked; }
            }
            char relative[1024];
            if (prop->is_asset_path == 2) {
                char field_name[64];
                lower_symbol(prop->name, field_name, sizeof(field_name));
                if (model_written) fprintf(g_scene_source, "    .%s = &%s_model,\n", field_name, var_names[v]);
                else fprintf(g_scene_source, "    .%s = 0,\n", field_name);
                continue;
            }
            if (prop->is_asset_path == 3) value = NULL;
            if (prop->is_asset_path && value != NULL && node_source_is_modern()) {
                project_relative_asset(value, relative, sizeof(relative));
                value = relative;
            }
            char field[64];
            lower_symbol(prop->name, field, sizeof(field));
            fprintf(g_scene_source, "    .%s = ", field);
            write_initializer_value(g_scene_source, prop, value);
            fputs(",\n", g_scene_source);

            if (prop->is_asset_path && prop->is_asset_path != 3 && kv != NULL && kv->value[0] != '\0') {
                const rscene_kv_t *rw = find_prop(node, "Raw Width");
                const rscene_kv_t *rh = find_prop(node, "Raw Height");
                const rscene_kv_t *rf = find_prop(node, "Raw Format");
                export_scene_add_image_path_with_raw(kv->value,
                    rw != NULL ? atoi(rw->value) : 0,
                    rh != NULL ? atoi(rh->value) : 0,
                    rf != NULL ? atoi(rf->value) : 0);
            }
        }
        fputs("};\n", g_scene_source);
    }

    static const char *const STAGES[4][2] = {
        { "load", "init" }, { "update", "update" }, { "draw", "draw" }, { "unload", "destroy" }
    };
    for (int stage = 0; stage < 4; stage++) {
        const char *args = stage == 1 ? "float delta_time" : "void";
        fprintf(g_scene_header, "void scene_%s_%s(%s);\n", scene_id, STAGES[stage][0], args);
        fprintf(g_scene_source, "void scene_%s_%s(%s) {\n", scene_id, STAGES[stage][0], args);
        if (stage == 1) fputs("    (void)delta_time;\n", g_scene_source);
        for (int k = 0; k < valid_count; k++) {
            int v = stage == 3 ? valid_count - 1 - k : k;
            if (stage == 1) fprintf(g_scene_source, "    %s_update(&%s, delta_time);\n", type_symbols[v], var_names[v]);
            else fprintf(g_scene_source, "    %s_%s(&%s);\n", type_symbols[v], STAGES[stage][1], var_names[v]);
        }
        fputs("}\n", g_scene_source);
    }
    fputc('\n', g_scene_source);
    fputc('\n', g_scene_header);
    g_scene_total++;
    free(content);
}

static void write_c_literal(FILE *out, const char *text) {
    fputc('"', out);
    for (const char *c = text; *c != '\0'; c++) {
        if (*c == '"' || *c == '\\') fputc('\\', out);
        fputc(*c, out);
    }
    fputc('"', out);
}

static void write_scene_switch(FILE *out) {
    fputs("static int g_scene_active = -1;\n\n"
          "static void scene_leave(void) {\n"
          "    switch (g_scene_active) {\n", out);
    for (int i = 0; i < g_scene_name_count; i++)
        fprintf(out, "        case %d: scene_%s_unload(); break;\n", i, g_scene_names[i]);
    fputs("        default: break;\n"
          "    }\n"
          "    g_scene_active = -1;\n"
          "}\n\n", out);
    for (int i = 0; i < g_scene_name_count; i++) {
        fprintf(out, "int scene_switch_to_%s(void) {\n"
                     "    scene_leave();\n"
                     "    g_scene_active = %d;\n"
                     "    scene_%s_load();\n"
                     "    rebax_hook_scene_loaded(", g_scene_names[i], i, g_scene_names[i]);
        write_c_literal(out, g_scene_raw_names[i]);
        fputs(");\n    return 1;\n}\n\n", out);
    }
    for (int i = 0; i < g_scene_name_count; i++) {
        fprintf(out, "int scene_play_%s(void) {\n"
                     "    if (!rebax_init()) return 1;\n"
                     "    scene_switch_to_%s();\n"
                     "    scene_run();\n"
                     "    rebax_shutdown();\n"
                     "    return 0;\n"
                     "}\n\n", g_scene_names[i], g_scene_names[i]);
    }
    fputs("void scene_reload(void) {\n    switch (g_scene_active) {\n", out);
    for (int i = 0; i < g_scene_name_count; i++)
        fprintf(out, "        case %d: scene_%s_unload(); scene_%s_load(); break;\n", i, g_scene_names[i], g_scene_names[i]);
    fputs("        default: break;\n    }\n}\n\n"
          "void scene_update(float delta_time) {\n    (void)delta_time;\n    switch (g_scene_active) {\n", out);
    for (int i = 0; i < g_scene_name_count; i++)
        fprintf(out, "        case %d: scene_%s_update(delta_time); break;\n", i, g_scene_names[i]);
    fputs("        default: break;\n    }\n}\n\n"
          "void scene_draw(void) {\n    switch (g_scene_active) {\n", out);
    for (int i = 0; i < g_scene_name_count; i++)
        fprintf(out, "        case %d: scene_%s_draw(); break;\n", i, g_scene_names[i]);
    fputs("        default: break;\n    }\n}\n\n"
          "void scene_unload(void) {\n    scene_leave();\n}\n\n"
          "void scene_run(void) {\n"
          "    while (rebax_begin_frame()) {\n"
          "        rebax_hook_update(rebax_delta_time());\n"
          "        scene_update(rebax_delta_time());\n"
          "        scene_draw();\n"
          "        rebax_end_frame();\n"
          "    }\n"
          "    scene_unload();\n"
          "}\n\n"
          "const char *scene_current(void) {\n    switch (g_scene_active) {\n", out);
    for (int i = 0; i < g_scene_name_count; i++) {
        fprintf(out, "        case %d: return \"", i);
        for (const char *c = g_scene_raw_names[i]; *c != '\0'; c++) {
            if (*c == '"' || *c == '\\') fputc('\\', out);
            fputc(*c, out);
        }
        fputs("\";\n", out);
    }
    fputs("        default: return NULL;\n    }\n}\n", out);
}

static int find_scene_by_path(const char *path, size_t length) {
    const char *name = path;
    for (size_t i = 0; i < length; i++) {
        if (path[i] == '/' || path[i] == '\\' || path[i] == ':') name = path + i + 1;
    }
    size_t name_length = (size_t)(path + length - name);
    if (name_length > 7 && strncmp(name + name_length - 7, ".rscene", 7) == 0) name_length -= 7;
    for (int i = 0; i < g_scene_name_count; i++) {
        if (strlen(g_scene_raw_names[i]) == name_length && strncmp(g_scene_raw_names[i], name, name_length) == 0) return i;
    }
    return -1;
}

static int is_identifier_char(char c) {
    return isalnum((unsigned char)c) || c == '_';
}

int export_scene_rewrite_source(const char *source_path, const char *destination_path, const char *display_name) {
    long size = 0;
    char *text = export_read_whole_file(source_path, &size);
    if (text == NULL) return 0;
    size_t capacity = (size_t)size + 1024;
    char *out = (char *)malloc(capacity);
    if (out == NULL) { free(text); return 0; }
    size_t used = 0;
    int line = 1;
    int ok = 1;
    static const char *const keywords[2] = { "scene_load", "scene_play" };
    static const char *const replacements[2] = { "scene_switch_to_", "scene_play_" };
    int which;
    for (long i = 0; i < size && ok;) {
        char c = text[i];
        if (used + 512 > capacity) {
            capacity *= 2;
            char *grown = (char *)realloc(out, capacity);
            if (grown == NULL) { ok = 0; break; }
            out = grown;
        }
        if (c == '/' && i + 1 < size && text[i + 1] == '/') {
            while (i < size && text[i] != '\n') out[used++] = text[i++];
            continue;
        }
        if (c == '/' && i + 1 < size && text[i + 1] == '*') {
            out[used++] = text[i++];
            out[used++] = text[i++];
            while (i < size && !(text[i] == '*' && i + 1 < size && text[i + 1] == '/')) {
                if (text[i] == '\n') line++;
                if (used + 8 > capacity) { capacity *= 2; out = (char *)realloc(out, capacity); if (out == NULL) { ok = 0; break; } }
                out[used++] = text[i++];
            }
            if (!ok) break;
            if (i < size) { out[used++] = text[i++]; out[used++] = text[i++]; }
            continue;
        }
        if (c == '"' || c == '\'') {
            char quote = c;
            out[used++] = text[i++];
            while (i < size && text[i] != quote && text[i] != '\n') {
                if (text[i] == '\\' && i + 1 < size) out[used++] = text[i++];
                if (used + 8 > capacity) { capacity *= 2; out = (char *)realloc(out, capacity); if (out == NULL) { ok = 0; break; } }
                out[used++] = text[i++];
            }
            if (!ok) break;
            if (i < size && text[i] == quote) out[used++] = text[i++];
            continue;
        }
        if (c == '\n') line++;
        if (is_identifier_char(c)) {
            long start = i;
            while (i < size && is_identifier_char(text[i])) i++;
            which = -1;
            for (int k = 0; k < 2; k++) {
                if ((size_t)(i - start) == strlen(keywords[k]) && strncmp(text + start, keywords[k], strlen(keywords[k])) == 0) which = k;
            }
            if (which < 0) {
                if (used + (size_t)(i - start) + 8 > capacity) { capacity = capacity * 2 + (size_t)(i - start); out = (char *)realloc(out, capacity); if (out == NULL) { ok = 0; break; } }
                memcpy(out + used, text + start, (size_t)(i - start));
                used += (size_t)(i - start);
                continue;
            }
            long cursor = i;
            int newlines = 0;
            while (cursor < size && isspace((unsigned char)text[cursor])) { if (text[cursor] == '\n') newlines++; cursor++; }
            if (cursor < size && text[cursor] == '(') {
                cursor++;
                while (cursor < size && isspace((unsigned char)text[cursor])) { if (text[cursor] == '\n') newlines++; cursor++; }
                if (cursor < size && text[cursor] == '"') {
                    long literal = ++cursor;
                    while (cursor < size && text[cursor] != '"' && text[cursor] != '\n') { if (text[cursor] == '\\') cursor++; cursor++; }
                    if (cursor < size && text[cursor] == '"') {
                        long literal_end = cursor++;
                        while (cursor < size && isspace((unsigned char)text[cursor])) { if (text[cursor] == '\n') newlines++; cursor++; }
                        if (cursor < size && text[cursor] == ')') {
                            int index = find_scene_by_path(text + literal, (size_t)(literal_end - literal));
                            if (index < 0) {
                                log_pushf("[exporter] FAILED: %s line %d: the scene \"%.*s\" does not exist in the project.", display_name, line, (int)(literal_end - literal), text + literal);
                                ok = 0;
                                break;
                            }
                            used += (size_t)snprintf(out + used, capacity - used, "%s%s()", replacements[which], g_scene_names[index]);
                            for (int n = 0; n < newlines; n++) out[used++] = '\n';
                            line += newlines;
                            i = cursor + 1;
                            continue;
                        }
                    }
                }
            }
            log_pushf("[exporter] FAILED: %s line %d: write the scene name in quotes, for example %s(\"main\").", display_name, line, keywords[which]);
            ok = 0;
            break;
        }
        out[used++] = text[i++];
    }
    if (ok) {
        FILE *file = fopen(destination_path, "wb");
        if (file == NULL) ok = 0;
        else {
            ok = fwrite(out, 1, used, file) == used;
            fclose(file);
        }
    }
    free(out);
    free(text);
    return ok;
}

int export_scenes_generate(const char *project_root, const char *src_dir) {
    char source_path[1600], header_path[1600];
    snprintf(source_path, sizeof(source_path), "%s/rebax_scenes.c", src_dir);
    snprintf(header_path, sizeof(header_path), "%s/rebax_scenes.h", src_dir);
    char body_path[1600];
    snprintf(body_path, sizeof(body_path), "%s/.rebax_scenes_body", src_dir);

    g_scene_source = fopen(body_path, "w");
    g_scene_header = fopen(header_path, "w");
    if (g_scene_source == NULL || g_scene_header == NULL) {
        if (g_scene_source != NULL) fclose(g_scene_source);
        if (g_scene_header != NULL) fclose(g_scene_header);
        g_scene_source = NULL;
        g_scene_header = NULL;
        return 0;
    }
    g_scene_name_count = 0;
    g_scene_total = 0;
    g_header_type_count = 0;

    char header_body_path[1600];
    snprintf(header_body_path, sizeof(header_body_path), "%s/.rebax_scenes_hbody", src_dir);
    FILE *real_header = g_scene_header;
    g_scene_header = fopen(header_body_path, "w");
    if (g_scene_header == NULL) { fclose(real_header); fclose(g_scene_source); g_scene_source = NULL; return 0; }

    export_scene_walk_rscene_files(project_root, generate_scene);

    fclose(g_scene_source);
    fclose(g_scene_header);
    g_scene_source = NULL;
    g_scene_header = NULL;

    fputs("#ifndef REBAX_SCENES_H\n#define REBAX_SCENES_H\n\n", real_header);
    for (int i = 0; i < g_header_type_count; i++) {
        char symbol[64];
        lower_symbol(g_header_types[i], symbol, sizeof(symbol));
        fprintf(real_header, "#include \"%s.h\"\n", symbol);
    }
    fputs("\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n\n", real_header);
    long size = 0;
    char *text = export_read_whole_file(header_body_path, &size);
    if (text != NULL) { fputs(text, real_header); free(text); }
    for (int i = 0; i < g_scene_name_count; i++) {
        fprintf(real_header, "int scene_switch_to_%s(void);\n", g_scene_names[i]);
        fprintf(real_header, "int scene_play_%s(void);\n", g_scene_names[i]);
    }
    fputs("static inline int scene_load(const char *scene_name) {\n"
          "    (void)scene_name;\n"
          "    return 1;\n"
          "}\n"
          "static inline int scene_play(const char *scene_name) {\n"
          "    (void)scene_name;\n"
          "    return 0;\n"
          "}\n"
          "void scene_reload(void);\n"
          "void scene_update(float delta_time);\n"
          "void scene_draw(void);\n"
          "void scene_unload(void);\n"
          "void scene_run(void);\n"
          "const char *scene_current(void);\n"
          "void rebax_hook_start(void);\n"
          "void rebax_hook_update(float delta_time);\n"
          "void rebax_hook_scene_loaded(const char *scene_name);\n\n", real_header);
    fputs("#ifdef __cplusplus\n}\n#endif\n\n#endif\n", real_header);
    fclose(real_header);
    remove(header_body_path);

    FILE *out = fopen(source_path, "w");
    if (out == NULL) { remove(body_path); return 0; }
    fputs("#include <stddef.h>\n#include \"rebax.h\"\n#include \"rebax_scenes.h\"\n\n", out);
    text = export_read_whole_file(body_path, &size);
    if (text != NULL) { fputs(text, out); free(text); }
    write_scene_switch(out);
    fclose(out);
    remove(body_path);
    log_pushf("[exporter] scenes converted to native code: %d", g_scene_total);
    return 1;
}

int export_scene_choose_main(const char *wanted, char *symbol, size_t symbol_size, char *chosen_name, size_t chosen_size) {
    int pick = -1;
    if (g_scene_name_count <= 0) return 0;
    if (wanted != NULL && wanted[0] != '\0') {
        for (int i = 0; i < g_scene_name_count; i++)
            if (strcmp(g_scene_raw_names[i], wanted) == 0) { pick = i; break; }
        if (pick < 0) log_pushf("[exporter] the main scene \"%s\" was not found; using a fallback scene.", wanted);
    }
    if (pick < 0) {
        for (int i = 0; i < g_scene_name_count; i++)
            if (strcmp(g_scene_raw_names[i], "main") == 0) { pick = i; break; }
    }
    if (pick < 0) {
        pick = 0;
        for (int i = 1; i < g_scene_name_count; i++)
            if (strcmp(g_scene_raw_names[i], g_scene_raw_names[pick]) < 0) pick = i;
    }
    snprintf(symbol, symbol_size, "%s", g_scene_names[pick]);
    snprintf(chosen_name, chosen_size, "%s", g_scene_raw_names[pick]);
    return 1;
}

void export_scene_reset(void) {
    g_parsed_node_count = 0;
}
