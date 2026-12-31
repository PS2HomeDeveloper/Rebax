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
#include "editor/core/autosave.h"
#include "editor/development/2d/development_2d.h"
#include "editor/development/3d/development_3d.h"
#include "editor/development/script/code_editor.h"
#include "editor/dialogs/add_node.h"
#include "editor/dialogs/close_scene.h"
#include "editor/dialogs/context_menu.h"
#include "editor/dialogs/emulator_select.h"
#include "editor/dialogs/image_convert.h"
#include "editor/dialogs/model_convert.h"
#include "editor/dialogs/export.h"
#include "editor/dialogs/project_settings_dialog.h"
#include "editor/dialogs/prompt.h"
#include "editor/dialogs/ps2_network.h"
#include "editor/panels/file_system.h"
#include "editor/panels/problems.h"
#include "editor/panels/properties.h"
#include "editor/panels/run_controls.h"
#include "editor/panels/scene_tabs.h"
#include "editor/panels/scene_tree.h"
#include "editor/resource_editors/image_editor.h"
#include "editor/ui/common.h"
#include "editor/ui/kit.h"
#include "editor/ui/layout.h"
#include "editor/ui/tabs.h"
#include "editor/ui/theme.h"
#include "platform/common/window.h"
#include "scene/scene_data.h"

workspace_state_t editor_workspace_state = {
    260, 300, 300, 300, 220, SPLITTER_NONE, SPLITTER_NONE, EDITOR_CAMERA_MODE_3D, CAMERA_TAB_3D
};

static workspace_state_t *const ws = &editor_workspace_state;

static ui_tabs_t g_camera_tabs;
static ui_tab_item_t g_camera_tab_items[CAMERA_TAB_COUNT] = {
    {"3D", 0}, {"2D", 0}, {"Script", 0}
};
static int g_ui_ready = 0;

static void ensure_ui_ready(void) {
    if (g_ui_ready) return;
    g_ui_ready = 1;
    ui_tabs_style_t tabs_style = ui_tabs_default_style();
    tabs_style.height = TAB_BAR_HEIGHT;
    editor_workspace_scene_tabs_init(&tabs_style);
    ui_tabs_style_t camera_style = tabs_style;
    camera_style.flat = 1;
    camera_style.height = CAMERA_TOP_BAR_HEIGHT;
    ui_tabs_init(&g_camera_tabs, CAMERA_TAB_COUNT, &camera_style);
    editor_workspace_panels_init(&tabs_style);
}

void editor_workspace_set_camera_mode(editor_camera_mode_t mode) {
    ws->camera_mode = mode;
    ws->camera_tab = (mode == EDITOR_CAMERA_MODE_3D) ? CAMERA_TAB_3D : CAMERA_TAB_2D;
}

void editor_workspace_activate_script(void) {
    ws->camera_tab = CAMERA_TAB_SCRIPT;
    code_editor_set_active(1);
}

int editor_workspace_column_height(int window_h) {
    int h = window_h - TOOLBAR_HEIGHT - STATUS_HEIGHT;
    return h > 0 ? h : 0;
}

void editor_workspace_center_geometry(int window_w, int window_h, center_geo_t *g) {
    int col_h = editor_workspace_column_height(window_h);
    int camera_h = col_h - ws->bottom_height;
    g->x = ws->left_width + PANEL_PAD;
    g->w = window_w - ws->left_width - ws->right_width - PANEL_PAD * 2;
    g->top_y = TOOLBAR_HEIGHT + PANEL_PAD;
    g->top_h = camera_h - PANEL_PAD * 2;
    g->scene_y = g->top_y;
    g->camera_y = g->scene_y + SCENE_TABS_BAR_HEIGHT;
    g->view_y = g->camera_y + CAMERA_TOP_BAR_HEIGHT;
    g->view_h = g->top_y + g->top_h - 1 - g->view_y;
    g->bottom_y = TOOLBAR_HEIGHT + camera_h + PANEL_PAD;
    g->bottom_h = ws->bottom_height - PANEL_PAD * 2;
}

static int clamp_split(int value, int col_h) {
    int min_h = TAB_BAR_HEIGHT + PANEL_PAD * 2 + 10;
    int max_value = col_h - min_h;
    if (max_value < min_h) return col_h / 2;
    if (value < min_h) return min_h;
    if (value > max_value) return max_value;
    return value;
}

static void fit_layout(int window_w, int window_h) {
    int col_h = editor_workspace_column_height(window_h);
    int max_side = window_w - CAMERA_MIN_W;
    ws->left_split_y = clamp_split(ws->left_split_y, col_h);
    ws->right_split_y = clamp_split(ws->right_split_y, col_h);
    if (ws->bottom_height < BOTTOM_MIN_H) ws->bottom_height = BOTTOM_MIN_H;
    if (ws->left_width + ws->right_width > max_side && max_side > 0) {
        int excess = ws->left_width + ws->right_width - max_side;
        int from_left = excess / 2;
        ws->left_width -= from_left;
        ws->right_width -= excess - from_left;
        if (ws->left_width < 0) ws->left_width = 0;
        if (ws->right_width < 0) ws->right_width = 0;
    }
}

static void update_splitters(int window_w, int window_h, int mx, int my) {
    int col_top = TOOLBAR_HEIGHT, col_h = editor_workspace_column_height(window_h);
    int right_x = window_w - ws->right_width;
    int center_x = ws->left_width, center_w = window_w - ws->left_width - ws->right_width;
    int left_inner_y = col_top + ws->left_split_y;
    int right_inner_y = col_top + ws->right_split_y;
    int camera_bottom_y = col_top + col_h - ws->bottom_height;
    if (ws->dragging != SPLITTER_NONE) ws->hovered = ws->dragging;
    else {
        ws->hovered = SPLITTER_NONE;
        if (ui_point_in_rect(mx, my, ws->left_width - SPLITTER_THICKNESS / 2, col_top, SPLITTER_THICKNESS, col_h)) ws->hovered = SPLITTER_LEFT_RIGHT_COL;
        else if (ui_point_in_rect(mx, my, right_x - SPLITTER_THICKNESS / 2, col_top, SPLITTER_THICKNESS, col_h)) ws->hovered = SPLITTER_CENTER_RIGHT_COL;
        else if (ui_point_in_rect(mx, my, 0, left_inner_y - SPLITTER_THICKNESS / 2, ws->left_width - SPLITTER_THICKNESS / 2, SPLITTER_THICKNESS)) ws->hovered = SPLITTER_LEFT_INNER;
        else if (ui_point_in_rect(mx, my, right_x + SPLITTER_THICKNESS / 2, right_inner_y - SPLITTER_THICKNESS / 2, ws->right_width - SPLITTER_THICKNESS / 2, SPLITTER_THICKNESS)) ws->hovered = SPLITTER_RIGHT_INNER;
        else if (ui_point_in_rect(mx, my, center_x + SPLITTER_THICKNESS / 2, camera_bottom_y - SPLITTER_THICKNESS / 2, center_w - SPLITTER_THICKNESS, SPLITTER_THICKNESS)) ws->hovered = SPLITTER_CAMERA_BOTTOM;
    }
    if (ws->hovered == SPLITTER_LEFT_RIGHT_COL || ws->hovered == SPLITTER_CENTER_RIGHT_COL) window_set_cursor(1);
    else if (ws->hovered != SPLITTER_NONE) window_set_cursor(2);
    if (ws->dragging == SPLITTER_NONE && window_mouse_left_just_pressed()) ws->dragging = ws->hovered;
    if (!window_mouse_left_down()) ws->dragging = SPLITTER_NONE;
    switch (ws->dragging) {
        case SPLITTER_LEFT_RIGHT_COL: {
            int max_w = window_w - ws->right_width - CAMERA_MIN_W;
            ws->left_width = mx; if (ws->left_width < 0) ws->left_width = 0; if (ws->left_width > max_w) ws->left_width = max_w > 0 ? max_w : 0; break;
        }
        case SPLITTER_CENTER_RIGHT_COL: {
            int max_w = window_w - ws->left_width - CAMERA_MIN_W;
            ws->right_width = window_w - mx; if (ws->right_width < 0) ws->right_width = 0; if (ws->right_width > max_w) ws->right_width = max_w > 0 ? max_w : 0; break;
        }
        case SPLITTER_LEFT_INNER: ws->left_split_y = clamp_split(my - col_top, col_h); break;
        case SPLITTER_RIGHT_INNER: ws->right_split_y = clamp_split(my - col_top, col_h); break;
        case SPLITTER_CAMERA_BOTTOM: {
            int max_h = col_h - CAMERA_MIN_H - SCENE_TABS_BAR_HEIGHT - CAMERA_TOP_BAR_HEIGHT;
            ws->bottom_height = col_top + col_h - my; if (ws->bottom_height < BOTTOM_MIN_H) ws->bottom_height = BOTTOM_MIN_H;
            if (ws->bottom_height > max_h) ws->bottom_height = max_h > 0 ? max_h : 0;
            break;
        }
        default: break;
    }
}

static ui_splitter_visual_t splitter_visual(splitter_id_t id) {
    if (ws->dragging == id) return UI_SPLITTER_ACTIVE;
    if (ws->hovered == id) return UI_SPLITTER_HOVER;
    return UI_SPLITTER_IDLE;
}

static void update_camera_view(const center_geo_t *g) {
    ui_tabs_set_items(&g_camera_tabs, g_camera_tab_items, CAMERA_TAB_COUNT);
    ui_tabs_set_selected(&g_camera_tabs, ws->camera_tab);
    ui_tabs_update(&g_camera_tabs, g->x, g->camera_y, g->w);
    int clicked = ui_tabs_clicked_index(&g_camera_tabs);
    if (clicked >= 0) {
        ws->camera_tab = (camera_tab_t)clicked;
        if (ws->camera_tab == CAMERA_TAB_3D) ws->camera_mode = EDITOR_CAMERA_MODE_3D;
        else if (ws->camera_tab == CAMERA_TAB_2D) ws->camera_mode = EDITOR_CAMERA_MODE_2D;
        else code_editor_set_active(1);
    }
    {
        static int s_last_scene_tab = -2;
        int active_tab = scene_tabs_active_index();
        if (active_tab != s_last_scene_tab) {
            int dimension = scene_data_preferred_dimension();
            s_last_scene_tab = active_tab;
            if (active_tab >= 0 && ws->camera_tab != CAMERA_TAB_SCRIPT && dimension != 0)
                editor_workspace_set_camera_mode(dimension == 2 ? EDITOR_CAMERA_MODE_3D : EDITOR_CAMERA_MODE_2D);
        }
    }
    int vx = g->x + 1, vw = g->w - 2;
    if (ws->camera_tab == CAMERA_TAB_SCRIPT) {
        code_editor_set_active(1);
        code_editor_update(vx, g->view_y, vw, g->view_h);
    } else {
        if (ws->camera_mode == EDITOR_CAMERA_MODE_3D) development_3d_update(vx, g->view_y, vw, g->view_h);
        else development_2d_update(vx, g->view_y, vw, g->view_h);
    }
}

void editor_workspace_update(int window_w, int window_h) {
    static int panels_restored = 0;
    ensure_ui_ready();
    fit_layout(window_w, window_h);
    if (!panels_restored) { panels_restored = 1; editor_workspace_layout_restore_panels(); }
    autosave_update();
    editor_workspace_layout_tick();

    int run_menu_was_open = run_controls_menu_is_open();
    run_controls_update(window_w);
    if (run_menu_was_open) return;
    if (editor_workspace_toolbar_update(window_w)) return;

    center_geo_t g;
    editor_workspace_center_geometry(window_w, window_h, &g);
    if (editor_workspace_scene_tabs_update(&g)) return;

    if (ws->camera_tab != CAMERA_TAB_SCRIPT) code_editor_set_active(0);
    if (editor_workspace_panels_update(window_w, window_h)) return;

    update_camera_view(&g);
    problems_update(g.x, g.bottom_y, g.w, g.bottom_h, TAB_BAR_HEIGHT);
    update_splitters(window_w, window_h, window_mouse_x(), window_mouse_y());
}

void editor_workspace_draw(int window_w, int window_h) {
    ensure_ui_ready();
    fit_layout(window_w, window_h);
    int col_top = TOOLBAR_HEIGHT, col_h = editor_workspace_column_height(window_h);
    int right_x = window_w - ws->right_width;
    int center_x = ws->left_width, center_w = window_w - ws->left_width - ws->right_width;
    int camera_h = col_h - ws->bottom_height;
    center_geo_t g;
    editor_workspace_center_geometry(window_w, window_h, &g);

    window_clear(UI_RGB(UI_COLOR_BLACK_MUTED));
    editor_workspace_toolbar_draw(window_w);
    run_controls_draw(window_w);

    editor_workspace_panels_draw(window_w, window_h);
    ui_layout_draw_panel(g.x, g.bottom_y, g.w, g.bottom_h, TAB_BAR_HEIGHT);
    problems_draw(g.x, g.bottom_y, g.w, g.bottom_h, TAB_BAR_HEIGHT);

    ui_layout_draw_panel(g.x, g.top_y, g.w, g.top_h, SCENE_TABS_BAR_HEIGHT);
    editor_workspace_scene_tabs_draw(&g);
    window_fill_rect(g.x + 1, g.camera_y + CAMERA_TOP_BAR_HEIGHT - 1, g.w - 2, 1, UI_RGB(UI_COLOR_SURFACE_BORDER));
    ui_tabs_draw(&g_camera_tabs, g.x, g.camera_y, g.w);

    int vx = g.x + 1, vw = g.w - 2;
    if (ws->camera_tab == CAMERA_TAB_SCRIPT) code_editor_draw(vx, g.view_y, vw, g.view_h);
    else if (ws->camera_mode == EDITOR_CAMERA_MODE_3D) development_3d_draw(vx, g.view_y, vw, g.view_h);
    else development_2d_draw(vx, g.view_y, vw, g.view_h);
    ui_kit_mask_bottom_corners(g.x, g.top_y, g.w, g.top_h, 6);

    ui_layout_draw_splitter(ws->left_width - SPLITTER_THICKNESS / 2, col_top, SPLITTER_THICKNESS, col_h, splitter_visual(SPLITTER_LEFT_RIGHT_COL));
    ui_layout_draw_splitter(right_x - SPLITTER_THICKNESS / 2, col_top, SPLITTER_THICKNESS, col_h, splitter_visual(SPLITTER_CENTER_RIGHT_COL));
    ui_layout_draw_splitter(0, col_top + ws->left_split_y - SPLITTER_THICKNESS / 2, ws->left_width - SPLITTER_THICKNESS / 2, SPLITTER_THICKNESS, splitter_visual(SPLITTER_LEFT_INNER));
    ui_layout_draw_splitter(right_x + SPLITTER_THICKNESS / 2, col_top + ws->right_split_y - SPLITTER_THICKNESS / 2, ws->right_width - SPLITTER_THICKNESS / 2, SPLITTER_THICKNESS, splitter_visual(SPLITTER_RIGHT_INNER));
    ui_layout_draw_splitter(center_x + SPLITTER_THICKNESS / 2, col_top + camera_h - SPLITTER_THICKNESS / 2, center_w - SPLITTER_THICKNESS, SPLITTER_THICKNESS, splitter_visual(SPLITTER_CAMERA_BOTTOM));

    editor_workspace_status_draw(window_w, window_h);
    run_controls_draw_menu(window_w);
}

void editor_workspace_shutdown(void) {
    editor_workspace_layout_save();
    problems_shutdown();
    editor_workspace_toolbar_shutdown();
    editor_workspace_status_shutdown();
    editor_workspace_scene_tabs_shutdown();
    ui_tabs_shutdown(&g_camera_tabs);
    editor_workspace_panels_shutdown();
    run_controls_shutdown();
    ps2_network_dialog_shutdown();
    emulator_select_dialog_shutdown();
    model_convert_dialog_shutdown();
    image_convert_dialog_shutdown();
    scene_tabs_shutdown();
    close_scene_dialog_shutdown();
    context_menu_shutdown();
    prompt_shutdown();
    image_editor_shutdown();
    export_dialog_shutdown();
    project_settings_dialog_shutdown();
    code_editor_shutdown();
    scene_tree_panel_shutdown();
    scene_data_shutdown();
    file_system_panel_shutdown();
    properties_panel_shutdown();
    add_node_dialog_shutdown();
    g_ui_ready = 0;
}
