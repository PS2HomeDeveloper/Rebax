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

#include "scene/scene_history.h"
#include "project/project_rules.h"
#include "editor/core/output_log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scene/current_scene.h"
#include "filesystem/rebax_fs.h"
#include "project/editor_state.h"
#include "scene/scene_data.h"
#include "editor/panels/properties.h"

#define SCENE_BUFFER_MAX (256 * 1024)

static char g_path[1024] = "";
static int g_dirty = 0;
static char g_display_name_buf[128] = "empty";

void current_scene_new(void) {
    scene_data_clear();
    properties_panel_clear_selection();
    g_path[0] = '\0';
    g_dirty = 0;
    strncpy(g_display_name_buf, "empty", sizeof(g_display_name_buf) - 1);
    g_display_name_buf[sizeof(g_display_name_buf) - 1] = '\0';
    scene_history_reset();
}

const char *current_scene_get_path(void) {
    return (g_path[0] != '\0') ? g_path : NULL;
}

int current_scene_is_dirty(void) {
    return g_dirty;
}

void current_scene_mark_dirty(void) {
    g_dirty = 1;
    scene_history_record();
}

void current_scene_set_dirty(int dirty) {
    g_dirty = dirty != 0;
}

static void extract_basename_no_ext(const char *path, char *out, size_t out_size) {
    const char *slash = strrchr(path, '/');
    const char *name_start = (slash != NULL) ? (slash + 1) : path;

    strncpy(out, name_start, out_size - 1);
    out[out_size - 1] = '\0';

    char *dot = strrchr(out, '.');
    if (dot != NULL) *dot = '\0';
}

const char *current_scene_get_display_name(void) {
    if (g_path[0] != '\0') {
        extract_basename_no_ext(g_path, g_display_name_buf, sizeof(g_display_name_buf));
        return g_display_name_buf;
    }

    if (scene_data_get_node_count() > 0) {
        const char *first_node_name = scene_data_get_name(0);
        if (first_node_name != NULL && first_node_name[0] != '\0') {
            strncpy(g_display_name_buf, first_node_name, sizeof(g_display_name_buf) - 1);
            g_display_name_buf[sizeof(g_display_name_buf) - 1] = '\0';
            return g_display_name_buf;
        }
    }

    strncpy(g_display_name_buf, "empty", sizeof(g_display_name_buf) - 1);
    g_display_name_buf[sizeof(g_display_name_buf) - 1] = '\0';
    return g_display_name_buf;
}

int current_scene_save_as(const char *path) {
    static char buffer[SCENE_BUFFER_MAX];

    if (project_scene_name_taken(path, path)) {
        char line[300];
        snprintf(line, sizeof(line), "Scene name already used in this project: %s", path);
        output_log_error(line);
        return 0;
    }

    int written = scene_data_serialize(buffer, sizeof(buffer));
    if (written < 0) return 0;

    if (!rebax_fs_write_atomic(path, buffer, (size_t)written)) return 0;

    strncpy(g_path, path, sizeof(g_path) - 1);
    g_path[sizeof(g_path) - 1] = '\0';
    g_dirty = 0;
    scene_history_mark_saved();
    editor_state_note_scene(g_path);
    return 1;
}

int current_scene_save(void) {
    if (g_path[0] == '\0') return 0;
    return current_scene_save_as(g_path);
}

int current_scene_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f == NULL) return 0;

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (size < 0 || size >= SCENE_BUFFER_MAX) { fclose(f); return 0; }

    char *buffer = malloc((size_t)size + 1);
    if (buffer == NULL) { fclose(f); return 0; }

    size_t read_count = fread(buffer, 1, (size_t)size, f);
    fclose(f);
    buffer[read_count] = '\0';

    int ok = scene_data_deserialize(buffer);
    free(buffer);
    if (!ok) return 0;
    properties_panel_clear_selection();

    strncpy(g_path, path, sizeof(g_path) - 1);
    g_path[sizeof(g_path) - 1] = '\0';
    g_dirty = 0;
    scene_history_reset();
    editor_state_note_scene(g_path);
    return 1;
}

void current_scene_restore_state(const char *path, int dirty) {
    if (path != NULL) {
        strncpy(g_path, path, sizeof(g_path) - 1);
        g_path[sizeof(g_path) - 1] = '\0';
    } else {
        g_path[0] = '\0';
    }
    g_dirty = dirty;
    scene_history_reset();
    if (g_path[0] != '\0') editor_state_note_scene(g_path);
}
