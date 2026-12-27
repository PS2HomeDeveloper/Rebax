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

#include "editor/core/workspace_internal.h"
#include "editor/development/script/code_editor.h"
#include "editor/dialogs/close_scene.h"
#include "editor/dialogs/file_manager.h"
#include "editor/panels/scene_tabs.h"
#include "editor/ui/common.h"
#include "editor/ui/icon_atlas.h"
#include "editor/ui/kit.h"
#include "editor/ui/layout.h"
#include "editor/ui/theme.h"
#include "platform/common/window.h"
#include "scene/current_scene.h"

#define SCENE_TAB_PLUS_SIZE 14
#define SCENE_TAB_PLUS_MARGIN 8

static ui_tabs_t g_tabs;
static ui_tab_item_t g_items[SCENE_TABS_MAX];
static char g_labels[SCENE_TABS_MAX][160];

void editor_workspace_scene_tabs_init(const ui_tabs_style_t *style) {
    ui_tabs_init(&g_tabs, SCENE_TABS_MAX, style);
}

void editor_workspace_scene_tabs_shutdown(void) {
    ui_tabs_shutdown(&g_tabs);
}

static int bar_width(const center_geo_t *g) {
    return g->w - SCENE_TAB_PLUS_SIZE - SCENE_TAB_PLUS_MARGIN * 2;
}

static int plus_x(const center_geo_t *g) {
    int limit = g->x + g->w - SCENE_TAB_PLUS_MARGIN - SCENE_TAB_PLUS_SIZE;
    int x = ui_tabs_end_x(&g_tabs, g->x, bar_width(g)) + 4;
    return x < limit ? x : limit;
}

static void build_tabs(void) {
    int count = scene_tabs_count();
    for (int i = 0; i < count && i < SCENE_TABS_MAX; i++) {
        snprintf(g_labels[i], sizeof(g_labels[i]), "%s%s",
                 scene_tabs_get_display_name(i), scene_tabs_get_dirty(i) ? " *" : "");
        g_items[i].label = g_labels[i];
        g_items[i].closable = 1;
    }
    ui_tabs_set_items(&g_tabs, g_items, count);
    ui_tabs_set_selected(&g_tabs, scene_tabs_active_index());
}

static void on_close_save_picked(const char *picked_path, void *user_data) {
    int tab_index = *(int *)user_data;
    if (picked_path != NULL) {
        if (current_scene_save_as(picked_path)) scene_tabs_close(tab_index);
    }
    free(user_data);
}

static void apply_close_result(close_scene_result_t result, int tab_index) {
    if (result == CLOSE_SCENE_RESULT_DONT_SAVE) scene_tabs_close(tab_index);
    else if (result == CLOSE_SCENE_RESULT_SAVE) {
        if (current_scene_get_path() != NULL) {
            current_scene_save();
            scene_tabs_close(tab_index);
        } else {
            int *saved_index = malloc(sizeof(*saved_index));
            if (saved_index != NULL) {
                *saved_index = tab_index;
                char name[160];
                snprintf(name, sizeof(name), "%s.rscene", current_scene_get_display_name());
                file_manager_open_save(FILE_MANAGER_ROOT_SCENES, name, on_close_save_picked, saved_index);
            }
        }
    }
}

static void request_close(int index) {
    if (scene_tabs_get_dirty(index)) {
        scene_tabs_switch_to(index);
        close_scene_dialog_open(CLOSE_SCENE_TARGET_SCENE, index);
    } else {
        scene_tabs_close(index);
    }
}

int editor_workspace_scene_tabs_update(const center_geo_t *g) {
    int mx = window_mouse_x(), my = window_mouse_y();
    build_tabs();
    ui_tabs_update(&g_tabs, g->x, g->scene_y, bar_width(g));
    int close_tab = ui_tabs_close_clicked_index(&g_tabs);
    if (close_tab >= 0) { request_close(close_tab); return 1; }
    int clicked = ui_tabs_clicked_index(&g_tabs);
    if (clicked >= 0 && clicked != scene_tabs_active_index()) scene_tabs_switch_to(clicked);
    int px = plus_x(g);
    if (ui_point_in_rect(mx, my, px - 3, g->scene_y + 3, SCENE_TAB_PLUS_SIZE + 6, SCENE_TAB_PLUS_SIZE + 6)) {
        window_set_cursor(4);
        if (window_mouse_left_just_pressed()) scene_tabs_new();
    }
    return 0;
}

void editor_workspace_scene_tabs_draw(const center_geo_t *g) {
    ui_tabs_draw(&g_tabs, g->x, g->scene_y, bar_width(g));
    int px = plus_x(g);
    int py = g->scene_y + (SCENE_TABS_BAR_HEIGHT - SCENE_TAB_PLUS_SIZE) / 2;
    if (ui_point_in_rect(window_mouse_x(), window_mouse_y(), px - 3, g->scene_y + 3, SCENE_TAB_PLUS_SIZE + 6, SCENE_TAB_PLUS_SIZE + 6))
        ui_kit_fill_corners(px - 4, py - 4, SCENE_TAB_PLUS_SIZE + 8, SCENE_TAB_PLUS_SIZE + 8, 5, 1, 1, UI_RGB(UI_COLOR_SURFACE_CONTROL), 255);
    icon_atlas_draw(ICON_add, px, py, SCENE_TAB_PLUS_SIZE);
}

void editor_workspace_poll(void) {
    close_scene_result_t result = close_scene_dialog_consume_result(CLOSE_SCENE_TARGET_SCENE);
    if (result != CLOSE_SCENE_RESULT_NONE) apply_close_result(result, close_scene_dialog_get_tab_index());
    code_editor_poll();
}
