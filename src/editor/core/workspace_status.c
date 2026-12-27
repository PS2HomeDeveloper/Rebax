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
#include <string.h>

#include "app/i18n.h"
#include "editor/core/workspace_internal.h"
#include "editor/ui/common.h"
#include "editor/ui/font.h"
#include "editor/ui/theme.h"
#include "platform/common/window.h"
#include "project/current_project.h"

#define STATUS_PARTS 4

static window_texture_t *g_tex[STATUS_PARTS];
static int g_w[STATUS_PARTS], g_h[STATUS_PARTS];
static char g_cache[800];
static unsigned g_revision_seen = 0;

void editor_workspace_status_shutdown(void) {
    for (int i = 0; i < STATUS_PARTS; i++) {
        if (g_tex[i] != NULL) window_destroy_texture(g_tex[i]);
        g_tex[i] = NULL;
    }
    g_cache[0] = '\0';
}

static void refresh(const char *status, const char *parts[STATUS_PARTS]) {
    if (g_revision_seen != ui_theme_revision()) {
        editor_workspace_status_shutdown();
        g_revision_seen = ui_theme_revision();
    }
    if (strcmp(status, g_cache) == 0) return;
    for (int i = 0; i < STATUS_PARTS; i++) {
        if (g_tex[i]) window_destroy_texture(g_tex[i]);
        g_tex[i] = parts[i] != NULL ? ui_make_text_texture(parts[i], FONT_WEIGHT_REGULAR, 10, &g_w[i], &g_h[i]) : NULL;
    }
    snprintf(g_cache, sizeof(g_cache), "%s", status);
}

void editor_workspace_status_draw(int window_w, int window_h) {
    const char *project_path = current_project_get_path();
    char status[800];
    const char *parts[STATUS_PARTS] = { NULL, NULL, NULL, NULL };
    if (project_path) {
        const char *name = strrchr(project_path, '/');
        const char *win_name = strrchr(project_path, '\\');
        if (win_name && (!name || win_name > name)) name = win_name;
        name = name ? name + 1 : project_path;
        parts[0] = tr("Project:");
        parts[1] = name;
        parts[2] = tr("Path:");
        parts[3] = project_path;
        snprintf(status, sizeof(status), "%s|%s|%s|%s", parts[0], parts[1], parts[2], parts[3]);
    } else {
        parts[0] = tr("No project");
        snprintf(status, sizeof(status), "%s", parts[0]);
    }
    refresh(status, parts);
    window_fill_rect(0, window_h - STATUS_HEIGHT, window_w, STATUS_HEIGHT, UI_RGB(UI_COLOR_HEADER));
    window_fill_rect(0, window_h - STATUS_HEIGHT, window_w, 1, UI_RGB(UI_COLOR_SURFACE_BORDER));
    int cursor = 12;
    for (int i = 0; i < STATUS_PARTS; i++) {
        if (g_tex[i] == NULL) continue;
        window_draw_texture_tinted(g_tex[i], cursor, window_h - STATUS_HEIGHT + (STATUS_HEIGHT - g_h[i]) / 2, g_w[i], g_h[i], UI_RGB(i % 2 == 0 ? UI_COLOR_TEXT_FAINT : UI_COLOR_TEXT_MUTED));
        cursor += g_w[i];
        if (i == 1) {
            cursor += 14;
            window_fill_rect(cursor, window_h - STATUS_HEIGHT + 5, 1, STATUS_HEIGHT - 10, UI_RGB(UI_COLOR_SURFACE_BORDER));
            cursor += 15;
        } else cursor += 6;
    }
}
