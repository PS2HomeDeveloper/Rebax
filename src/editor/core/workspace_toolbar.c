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

#include "editor/core/workspace_internal.h"
#include "app/app_state.h"
#include "editor/core/project_session.h"
#include "editor/dialogs/export.h"
#include "editor/dialogs/project_settings_dialog.h"
#include "editor/screens/settings_page.h"
#include "editor/ui/common.h"
#include "editor/ui/font.h"
#include "editor/ui/kit.h"
#include "editor/ui/theme.h"
#include "platform/common/window.h"

typedef enum {
    TOOLBAR_EXPORT,
    TOOLBAR_PROJECT_SETTINGS,
    TOOLBAR_PROJECTS,
    TOOLBAR_EDITOR_SETTINGS,
    TOOLBAR_ITEM_COUNT
} toolbar_item_t;

static const char *g_labels[TOOLBAR_ITEM_COUNT] = {
    "Export", "Project Settings", "Projects", "Editor Settings"
};
static window_texture_t *g_tex[TOOLBAR_ITEM_COUNT];
static int g_w[TOOLBAR_ITEM_COUNT];
static int g_h[TOOLBAR_ITEM_COUNT];
static float g_anim[TOOLBAR_ITEM_COUNT];
static int g_hovered = -1;
static window_texture_t *g_brand_tex = NULL;
static int g_brand_w, g_brand_h;
static int g_ready = 0;
static unsigned g_revision_seen = 0;

void editor_workspace_toolbar_shutdown(void) {
    for (int i = 0; i < TOOLBAR_ITEM_COUNT; i++) {
        if (g_tex[i] != NULL) window_destroy_texture(g_tex[i]);
        g_tex[i] = NULL;
    }
    if (g_brand_tex != NULL) window_destroy_texture(g_brand_tex);
    g_brand_tex = NULL;
    g_ready = 0;
}

static void ensure_textures(void) {
    if (g_ready && g_revision_seen == ui_theme_revision()) return;
    editor_workspace_toolbar_shutdown();
    g_ready = 1;
    g_revision_seen = ui_theme_revision();
    g_brand_tex = ui_make_text_texture("Rebax", FONT_WEIGHT_BOLD, 16, &g_brand_w, &g_brand_h);
    for (int i = 0; i < TOOLBAR_ITEM_COUNT; i++)
        g_tex[i] = ui_make_text_texture(g_labels[i], FONT_WEIGHT_REGULAR, 13, &g_w[i], &g_h[i]);
}

static void item_positions(int window_w, int out_x[TOOLBAR_ITEM_COUNT]) {
    int x = window_w - 16;
    for (int i = 0; i < TOOLBAR_ITEM_COUNT; i++) {
        x -= g_w[i];
        out_x[i] = x;
        x -= 24;
    }
}

static void activate(toolbar_item_t item) {
    switch (item) {
        case TOOLBAR_EXPORT:
            export_dialog_open();
            break;
        case TOOLBAR_PROJECT_SETTINGS:
            project_settings_dialog_open();
            break;
        case TOOLBAR_PROJECTS:
            export_dialog_shutdown();
            project_settings_dialog_shutdown();
            project_session_close();
            app_state_set_screen(APP_SCREEN_PROJECT_CENTER);
            break;
        case TOOLBAR_EDITOR_SETTINGS:
            settings_page_open();
            app_state_open_settings(APP_SCREEN_EDITOR);
            break;
        default:
            break;
    }
}

int editor_workspace_toolbar_update(int window_w) {
    ensure_textures();
    int mx = window_mouse_x(), my = window_mouse_y();
    int x[TOOLBAR_ITEM_COUNT];
    item_positions(window_w, x);
    g_hovered = -1;
    for (int i = 0; i < TOOLBAR_ITEM_COUNT; i++) {
        if (!ui_point_in_rect(mx, my, x[i] - 10, 7, g_w[i] + 20, TOOLBAR_HEIGHT - 14)) continue;
        g_hovered = i;
        if (window_mouse_left_just_pressed()) {
            activate((toolbar_item_t)i);
            return 1;
        }
    }
    if (g_hovered >= 0) window_set_cursor(4);
    return 0;
}

void editor_workspace_toolbar_draw(int window_w) {
    ensure_textures();
    window_fill_rect(0, 0, window_w, TOOLBAR_HEIGHT, UI_RGB(UI_COLOR_HEADER));
    window_fill_rect(0, TOOLBAR_HEIGHT - 1, window_w, 1, UI_RGB(UI_COLOR_SURFACE_BORDER));
    ui_kit_fill_corners(14, (TOOLBAR_HEIGHT - 14) / 2, 14, 14, 4, 1, 1, UI_RGB(UI_COLOR_ACCENT_BRIGHT), 255);
    ui_kit_fill_corners(18, (TOOLBAR_HEIGHT - 14) / 2 + 4, 6, 6, 2, 1, 1, UI_RGB(UI_COLOR_HEADER), 255);
    if (g_brand_tex != NULL)
        window_draw_texture_tinted(g_brand_tex, 36, (TOOLBAR_HEIGHT - g_brand_h) / 2, g_brand_w, g_brand_h, UI_RGB(UI_COLOR_TEXT_BRIGHT));
    int x[TOOLBAR_ITEM_COUNT];
    item_positions(window_w, x);
    for (int i = 0; i < TOOLBAR_ITEM_COUNT; i++) {
        if (g_tex[i] == NULL) continue;
        g_anim[i] = ui_kit_approach(g_anim[i], i == g_hovered ? 1.0f : 0.0f, 9.0f);
        float level = g_anim[i];
        if (level > 0.01f)
            ui_kit_fill_corners(x[i] - 10, 7, g_w[i] + 20, TOOLBAR_HEIGHT - 14, 6, 1, 1, UI_RGB(UI_COLOR_SURFACE_CONTROL), (int)(level * 255));
        unsigned char tint = (unsigned char)(0x9C + level * 0x56);
        window_draw_texture_tinted(g_tex[i], x[i], (TOOLBAR_HEIGHT - g_h[i]) / 2, g_w[i], g_h[i], tint, tint, tint);
    }
}
