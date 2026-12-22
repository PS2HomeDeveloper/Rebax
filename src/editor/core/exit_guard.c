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

#include <stddef.h>
#include "editor/core/exit_guard.h"
#include "editor/core/workspace.h"
#include "editor/dialogs/prompt.h"
#include "editor/development/script/code_editor.h"
#include "editor/panels/scene_tabs.h"
#include "platform/common/window.h"
#include "project/current_project.h"

static int has_unsaved(void) {
    if (!current_project_is_open()) return 0;
    for (int i = 0; i < scene_tabs_count(); i++) if (scene_tabs_get_dirty(i)) return 1;
    return code_editor_is_dirty();
}

static void save_and_quit(const char *text, void *unused) {
    (void)text;
    (void)unused;
    scene_tabs_save_all();
    code_editor_save_current(0);
    if (code_editor_is_dirty()) {
        prompt_confirm_open("Script not saved", "A script has no file yet. Save it first, then close the engine.", "OK", 0, NULL, NULL);
        return;
    }
    editor_workspace_layout_save();
    window_confirm_close();
}

void exit_guard_update(void) {
    if (!window_close_requested()) return;
    if (!has_unsaved()) {
        editor_workspace_layout_save();
        window_confirm_close();
        return;
    }
    if (prompt_is_open()) return;
    prompt_confirm_open("Unsaved changes", "Some scenes or scripts have unsaved changes. Save them before closing?", "Save and Close", 0, save_and_quit, NULL);
}
