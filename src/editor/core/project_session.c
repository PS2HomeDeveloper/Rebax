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

#include "editor/core/project_session.h"

#include <stdio.h>
#include <string.h>

#include "editor/core/workspace.h"
#include "editor/development/script/code_editor.h"
#include "editor/panels/file_system.h"
#include "editor/panels/scene_tabs.h"
#include "editor/screens/project_center.h"
#include "project/current_project.h"
#include "project/project_workspace.h"
#include "project/project_catalog.h"
#include "project/project_file.h"

static void set_error(char *error, int cap, const char *text) {
    if (error != NULL && cap > 0) snprintf(error, (size_t)cap, "%s", text);
}

int project_session_open(const char *root, char *error, int error_cap) {
    project_settings_t settings;
    if (!project_file_load(root, &settings, error, error_cap)) return 0;

    const char *current = current_project_get_path();
    if (current != NULL && strcmp(current, root) == 0) {
        project_catalog_add(root);
        return 1;
    }

    for (int i = 0; i < scene_tabs_count(); i++) {
        if (scene_tabs_get_dirty(i)) {
            set_error(error, error_cap, "Save or close modified scenes before switching projects.");
            return 0;
        }
    }

    code_editor_save_current(0);
    if (code_editor_is_dirty()) {
        set_error(error, error_cap, "Save or close modified scripts before switching projects.");
        return 0;
    }

    editor_workspace_layout_save();
    code_editor_close_all();
    current_project_set(root, &settings);
    project_workspace_load(root);
    scene_tabs_shutdown();
    scene_tabs_init();
    file_system_panel_reset();
    editor_workspace_layout_restore();
    project_center_clear_search();
    project_catalog_add(root);
    return 1;
}

void project_session_close(void) {
    editor_workspace_layout_save();
    code_editor_save_current(0);
    code_editor_close_all();
    scene_tabs_shutdown();
    scene_tabs_init();
    current_project_clear();
    project_workspace_clear();
}
