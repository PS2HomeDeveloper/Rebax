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
#include "editor/core/autosave.h"
#include "editor/core/output_log.h"
#include "editor/development/script/code_editor.h"
#include "editor/panels/scene_tabs.h"
#include "platform/common/window.h"
#include "editor/ui/windows.h"
#include "project/current_project.h"
#include "scene/scene_history.h"

static unsigned int g_last_tick = 0;

static void report(int scenes, int script, const char *prefix) {
    char line[96];
    if (scenes + script == 0) return;
    snprintf(line, sizeof(line), "%s: %d scene(s)%s", prefix, scenes, script ? ", 1 script" : "");
    output_log_push(line);
}

void autosave_update(void) {
    if (!current_project_is_open()) return;
    int focus = code_editor_has_focus();
    if (!focus && !ui_windows_any_open()) {
        if (window_key_just_pressed_undo()) scene_history_undo();
        else if (window_key_just_pressed_redo()) scene_history_redo();
    }
    if (window_key_just_pressed_save_all()) {
        int scenes = scene_tabs_save_all();
        int script = code_editor_save_current(1);
        report(scenes, script, "Saved");
        g_last_tick = window_ticks();
        return;
    }
    if (window_key_just_pressed_save() && !focus) {
        report(scene_tabs_save_all(), 0, "Saved");
        g_last_tick = window_ticks();
        return;
    }
    const project_settings_t *project = current_project_get_settings();
    int seconds = project != NULL ? project->autosave_seconds : 0;
    if (seconds <= 0) { g_last_tick = window_ticks(); return; }
    if (window_ticks() - g_last_tick < (unsigned int)seconds * 1000u) return;
    g_last_tick = window_ticks();
    int scenes = scene_tabs_save_existing();
    int script = code_editor_save_current(0);
    report(scenes, script, "Autosaved");
}
