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

#include "project/project_workspace.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "filesystem/config_file.h"
#include "filesystem/rebax_fs.h"
#include "project/project_file.h"

#define WORKSPACE_FILE "workspace.cfg"
#define WORKSPACE_MAX_BYTES (64 * 1024)
#define REL_MAX 300
#define ROOT_MAX 1024

typedef struct {
    char root[ROOT_MAX];
    int exists;
    int tab;
    char scenes[PROJECT_WORKSPACE_MAX_SCENES][REL_MAX];
    int scene_count;
    int active_scene;
    char scripts[PROJECT_WORKSPACE_MAX_SCRIPTS][REL_MAX];
    int script_lines[PROJECT_WORKSPACE_MAX_SCRIPTS];
    int script_columns[PROJECT_WORKSPACE_MAX_SCRIPTS];
    int script_count;
    int active_script;
    char sections[PROJECT_WORKSPACE_MAX_SECTIONS][REL_MAX];
    int section_count;
    char export_platform[24];
    int export_release;
    char export_folder[1024];
} workspace_state_t;

static workspace_state_t g_state;

static int relative_path_ok(const char *rel) {
    return rel[0] != '\0' && rel[0] != '/' && strstr(rel, "..") == NULL && strchr(rel, '\\') == NULL && strchr(rel, '|') == NULL;
}

static void state_file(char *out, size_t cap) {
    char meta[1100];
    out[0] = '\0';
    if (g_state.root[0] == '\0' || !project_path_meta(g_state.root, meta, sizeof(meta))) return;
    snprintf(out, cap, "%s/%s", meta, WORKSPACE_FILE);
}

void project_workspace_clear(void) {
    memset(&g_state, 0, sizeof(g_state));
    g_state.tab = -1;
    g_state.active_scene = -1;
    g_state.active_script = -1;
    g_state.export_release = 1;
}

static void on_line(const char *key, const char *value, void *user) {
    (void)user;
    if (strcmp(key, "tab") == 0) {
        g_state.tab = atoi(value);
    } else if (strcmp(key, "active_scene") == 0) {
        g_state.active_scene = atoi(value);
    } else if (strcmp(key, "active_script") == 0) {
        g_state.active_script = atoi(value);
    } else if (strcmp(key, "scene") == 0) {
        if (g_state.scene_count < PROJECT_WORKSPACE_MAX_SCENES && relative_path_ok(value))
            snprintf(g_state.scenes[g_state.scene_count++], REL_MAX, "%s", value);
    } else if (strcmp(key, "script") == 0) {
        if (g_state.script_count >= PROJECT_WORKSPACE_MAX_SCRIPTS) return;
        char text[REL_MAX + 32];
        snprintf(text, sizeof(text), "%s", value);
        char *first = strchr(text, '|');
        int line = 1, column = 1;
        if (first != NULL) {
            *first++ = '\0';
            char *second = strchr(first, '|');
            if (second != NULL) { *second++ = '\0'; column = atoi(second); }
            line = atoi(first);
        }
        if (!relative_path_ok(text)) return;
        int i = g_state.script_count++;
        snprintf(g_state.scripts[i], REL_MAX, "%s", text);
        g_state.script_lines[i] = line > 0 ? line : 1;
        g_state.script_columns[i] = column > 0 ? column : 1;
    } else if (strcmp(key, "export_platform") == 0) {
        snprintf(g_state.export_platform, sizeof(g_state.export_platform), "%s", value);
    } else if (strcmp(key, "export_release") == 0) {
        g_state.export_release = atoi(value) != 0;
    } else if (strcmp(key, "export_folder") == 0) {
        snprintf(g_state.export_folder, sizeof(g_state.export_folder), "%s", value);
    } else if (strcmp(key, "section") == 0) {
        if (g_state.section_count < PROJECT_WORKSPACE_MAX_SECTIONS && relative_path_ok(value))
            snprintf(g_state.sections[g_state.section_count++], REL_MAX, "%s", value);
    }
}

void project_workspace_load(const char *root) {
    char path[1200];
    project_workspace_clear();
    if (root == NULL || root[0] == '\0') return;
    snprintf(g_state.root, sizeof(g_state.root), "%s", root);
    state_file(path, sizeof(path));
    g_state.exists = config_file_read(path, WORKSPACE_MAX_BYTES, on_line, NULL) == CONFIG_FILE_OK;
    if (g_state.active_scene >= g_state.scene_count) g_state.active_scene = g_state.scene_count - 1;
    if (g_state.active_script >= g_state.script_count) g_state.active_script = g_state.script_count - 1;
}

int project_workspace_exists(void) { return g_state.exists; }

void project_workspace_save(void) {
    char path[1200], meta[1100], text[REL_MAX + 40];
    if (g_state.root[0] == '\0') return;
    state_file(path, sizeof(path));
    project_path_meta(g_state.root, meta, sizeof(meta));
    rebax_fs_mkdir_p(meta);
    config_file_writer_t writer;
    config_file_writer_init(&writer);
    config_file_writer_int(&writer, "format", 1);
    config_file_writer_int(&writer, "tab", g_state.tab);
    for (int i = 0; i < g_state.scene_count; i++) config_file_writer_text(&writer, "scene", g_state.scenes[i]);
    config_file_writer_int(&writer, "active_scene", g_state.active_scene);
    for (int i = 0; i < g_state.script_count; i++) {
        snprintf(text, sizeof(text), "%s|%d|%d", g_state.scripts[i], g_state.script_lines[i], g_state.script_columns[i]);
        config_file_writer_text(&writer, "script", text);
    }
    config_file_writer_int(&writer, "active_script", g_state.active_script);
    for (int i = 0; i < g_state.section_count; i++) config_file_writer_text(&writer, "section", g_state.sections[i]);
    config_file_writer_text(&writer, "export_platform", g_state.export_platform);
    config_file_writer_int(&writer, "export_release", g_state.export_release);
    config_file_writer_text(&writer, "export_folder", g_state.export_folder);
    if (config_file_writer_save(&writer, path)) g_state.exists = 1;
    config_file_writer_free(&writer);
}

static int to_relative(const char *absolute, char *out) {
    size_t root_length = strlen(g_state.root);
    if (absolute == NULL || strncmp(absolute, g_state.root, root_length) != 0 || absolute[root_length] != '/') return 0;
    const char *rel = absolute + root_length + 1;
    if (strlen(rel) >= REL_MAX || !relative_path_ok(rel)) return 0;
    snprintf(out, REL_MAX, "%s", rel);
    return 1;
}

static int to_absolute(const char *rel, char *out, int cap) {
    char full[1400];
    snprintf(full, sizeof(full), "%s/%s", g_state.root, rel);
    if (!rebax_fs_exists(full) || snprintf(out, (size_t)cap, "%s", full) >= cap) return 0;
    return 1;
}

void project_workspace_set_tab(int tab) { g_state.tab = tab; }
int project_workspace_tab(void) { return g_state.tab; }

void project_workspace_set_scenes(const char *const *paths, int count, int active) {
    g_state.scene_count = 0;
    g_state.active_scene = -1;
    for (int i = 0; i < count && g_state.scene_count < PROJECT_WORKSPACE_MAX_SCENES; i++) {
        if (!to_relative(paths[i], g_state.scenes[g_state.scene_count])) continue;
        if (i == active) g_state.active_scene = g_state.scene_count;
        g_state.scene_count++;
    }
}

int project_workspace_scene_count(void) { return g_state.scene_count; }

int project_workspace_scene(int index, char *out, int cap) {
    if (index < 0 || index >= g_state.scene_count) return 0;
    return to_absolute(g_state.scenes[index], out, cap);
}

int project_workspace_active_scene(void) { return g_state.active_scene; }

void project_workspace_set_scripts(const char *const *paths, const int *lines, const int *columns, int count, int active) {
    g_state.script_count = 0;
    g_state.active_script = -1;
    for (int i = 0; i < count && g_state.script_count < PROJECT_WORKSPACE_MAX_SCRIPTS; i++) {
        int n = g_state.script_count;
        if (!to_relative(paths[i], g_state.scripts[n])) continue;
        g_state.script_lines[n] = lines[i];
        g_state.script_columns[n] = columns[i];
        if (i == active) g_state.active_script = n;
        g_state.script_count++;
    }
}

int project_workspace_script_count(void) { return g_state.script_count; }

int project_workspace_script(int index, char *out, int cap, int *line, int *column) {
    if (index < 0 || index >= g_state.script_count) return 0;
    if (!to_absolute(g_state.scripts[index], out, cap)) return 0;
    *line = g_state.script_lines[index];
    *column = g_state.script_columns[index];
    return 1;
}

int project_workspace_active_script(void) { return g_state.active_script; }

void project_workspace_set_sections(const char *const *dirs, int count) {
    g_state.section_count = 0;
    for (int i = 0; i < count && g_state.section_count < PROJECT_WORKSPACE_MAX_SECTIONS; i++) {
        if (strlen(dirs[i]) >= REL_MAX || !relative_path_ok(dirs[i])) continue;
        snprintf(g_state.sections[g_state.section_count++], REL_MAX, "%s", dirs[i]);
    }
}

int project_workspace_section_count(void) { return g_state.section_count; }

const char *project_workspace_section(int index) {
    return index >= 0 && index < g_state.section_count ? g_state.sections[index] : "";
}

void project_workspace_set_export(const char *platform_id, int release, const char *folder) {
    snprintf(g_state.export_platform, sizeof(g_state.export_platform), "%s", platform_id != NULL ? platform_id : "");
    g_state.export_release = release ? 1 : 0;
    snprintf(g_state.export_folder, sizeof(g_state.export_folder), "%s", folder != NULL ? folder : "");
}

const char *project_workspace_export_platform(void) { return g_state.export_platform; }
int project_workspace_export_release(void) { return g_state.export_release; }
const char *project_workspace_export_folder(void) { return g_state.export_folder; }
