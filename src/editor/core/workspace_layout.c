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

#include "app/engine_settings.h"
#include "editor/core/workspace_internal.h"
#include "editor/development/script/code_editor.h"
#include "editor/panels/file_system.h"
#include "editor/panels/scene_tabs.h"
#include "filesystem/rebax_fs.h"
#include "platform/common/window.h"
#include "project/current_project.h"
#include "project/project_file.h"
#include "project/project_workspace.h"

static const char PANEL_LEFT_KEY[] = "panel_left";
static const char PANEL_RIGHT_KEY[] = "panel_right";
static const char PANEL_LEFT_SPLIT_KEY[] = "panel_left_split";
static const char PANEL_RIGHT_SPLIT_KEY[] = "panel_right_split";
static const char PANEL_BOTTOM_KEY[] = "panel_bottom";

static int panel_value(const char *key, int fallback) {
    int value = engine_settings_get_int(key, fallback);
    return value >= 0 && value < 4000 ? value : fallback;
}

void editor_workspace_layout_restore_panels(void) {
    workspace_state_t *ws = &editor_workspace_state;
    ws->left_width = panel_value(PANEL_LEFT_KEY, ws->left_width);
    ws->right_width = panel_value(PANEL_RIGHT_KEY, ws->right_width);
    ws->left_split_y = panel_value(PANEL_LEFT_SPLIT_KEY, ws->left_split_y);
    ws->right_split_y = panel_value(PANEL_RIGHT_SPLIT_KEY, ws->right_split_y);
    ws->bottom_height = panel_value(PANEL_BOTTOM_KEY, ws->bottom_height);
    editor_workspace_panels_restore_arrangement();
}

void editor_workspace_layout_save_panels(void) {
    workspace_state_t *ws = &editor_workspace_state;
    int changed = 0;
    changed |= engine_settings_put_int(PANEL_LEFT_KEY, ws->left_width);
    changed |= engine_settings_put_int(PANEL_RIGHT_KEY, ws->right_width);
    changed |= engine_settings_put_int(PANEL_LEFT_SPLIT_KEY, ws->left_split_y);
    changed |= engine_settings_put_int(PANEL_RIGHT_SPLIT_KEY, ws->right_split_y);
    changed |= engine_settings_put_int(PANEL_BOTTOM_KEY, ws->bottom_height);
    editor_workspace_panels_save_arrangement();
    if (changed) engine_settings_save();
}

static unsigned hash_text(unsigned v, const char *text) {
    for (; text != NULL && *text; text++) v = v * 131u + (unsigned char)*text;
    return v;
}

static unsigned layout_signature(void) {
    workspace_state_t *ws = &editor_workspace_state;
    unsigned v = (unsigned)ws->left_width * 31u + (unsigned)ws->right_width;
    v = v * 31u + (unsigned)ws->left_split_y;
    v = v * 31u + (unsigned)ws->right_split_y;
    v = v * 31u + (unsigned)ws->bottom_height;
    v = v * 31u + (unsigned)ws->camera_tab;
    for (int i = 0; i < scene_tabs_count(); i++) v = hash_text(v * 31u + 1u, scene_tabs_get_path(i));
    v = v * 31u + (unsigned)(scene_tabs_active_index() + 1);
    for (int i = 0; i < code_editor_doc_count(); i++) v = hash_text(v * 31u + 2u, code_editor_doc_path(i));
    v = v * 31u + (unsigned)(code_editor_doc_active() + 1);
    int line, column;
    code_editor_doc_caret(code_editor_doc_active(), &line, &column);
    return v * 31u + (unsigned)line;
}

static unsigned g_layout_saved_sig;
static unsigned g_layout_changed_tick;
static int g_layout_pending;

void editor_workspace_layout_save(void) {
    workspace_state_t *ws = &editor_workspace_state;
    editor_workspace_layout_save_panels();
    if (!current_project_is_open()) return;
    const char *scenes[SCENE_TABS_MAX];
    const char *scripts[PROJECT_WORKSPACE_MAX_SCRIPTS];
    int lines[PROJECT_WORKSPACE_MAX_SCRIPTS], columns[PROJECT_WORKSPACE_MAX_SCRIPTS];
    int scene_count = scene_tabs_count();
    int script_count = code_editor_doc_count();
    if (scene_count > SCENE_TABS_MAX) scene_count = SCENE_TABS_MAX;
    if (script_count > PROJECT_WORKSPACE_MAX_SCRIPTS) script_count = PROJECT_WORKSPACE_MAX_SCRIPTS;
    for (int i = 0; i < scene_count; i++) scenes[i] = scene_tabs_get_path(i);
    for (int i = 0; i < script_count; i++) {
        scripts[i] = code_editor_doc_path(i);
        code_editor_doc_caret(i, &lines[i], &columns[i]);
    }
    project_workspace_set_scenes(scenes, scene_count, scene_tabs_active_index());
    project_workspace_set_scripts(scripts, lines, columns, script_count, code_editor_doc_active());
    project_workspace_set_tab((int)ws->camera_tab);
    project_workspace_save();
    g_layout_saved_sig = layout_signature();
    g_layout_pending = 0;
}

static void restore_scenes(void) {
    char path[1200];
    if (project_workspace_exists()) {
        for (int i = 0; i < project_workspace_scene_count(); i++)
            if (project_workspace_scene(i, path, sizeof(path))) file_system_panel_open_scene(path);
        if (project_workspace_scene(project_workspace_active_scene(), path, sizeof(path))) file_system_panel_open_scene(path);
        return;
    }
    const char *root = current_project_get_path();
    snprintf(path, sizeof(path), "%s/%s/main.rscene", root, PROJECT_SCENES_DIR);
    if (rebax_fs_exists(path)) file_system_panel_open_scene(path);
}

static void restore_scripts(void) {
    char path[1200];
    int line, column;
    for (int i = 0; i < project_workspace_script_count(); i++) {
        if (!project_workspace_script(i, path, sizeof(path), &line, &column) || !code_editor_open_path(path)) continue;
        code_editor_doc_set_caret(code_editor_doc_active(), line, column);
    }
    if (project_workspace_script(project_workspace_active_script(), path, sizeof(path), &line, &column)) code_editor_open_path(path);
}

void editor_workspace_layout_restore(void) {
    workspace_state_t *ws = &editor_workspace_state;
    if (!current_project_is_open()) return;
    restore_scenes();
    restore_scripts();
    int tab = project_workspace_tab();
    if (tab == CAMERA_TAB_SCRIPT && code_editor_doc_count() > 0) {
        ws->camera_tab = CAMERA_TAB_SCRIPT;
        code_editor_set_active(1);
    } else if (tab == CAMERA_TAB_2D) {
        editor_workspace_set_camera_mode(EDITOR_CAMERA_MODE_2D);
    } else if (tab == CAMERA_TAB_3D) {
        editor_workspace_set_camera_mode(EDITOR_CAMERA_MODE_3D);
    }
    editor_workspace_layout_save();
}

void editor_workspace_layout_tick(void) {
    workspace_state_t *ws = &editor_workspace_state;
    if (!current_project_is_open()) return;
    unsigned sig = layout_signature();
    if (sig == g_layout_saved_sig) { g_layout_pending = 0; return; }
    if (!g_layout_pending || ws->dragging != SPLITTER_NONE) { g_layout_pending = 1; g_layout_changed_tick = window_ticks(); return; }
    if (window_ticks() - g_layout_changed_tick > 800u) editor_workspace_layout_save();
}

