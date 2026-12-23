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
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "app/i18n.h"
#include "editor/core/workspace.h"
#include "platform/common/window.h"
#include "editor/ui/theme.h"
#include "editor/ui/common.h"
#include "editor/ui/tabs.h"
#include "editor/ui/layout.h"
#include "editor/ui/kit.h"
#include "editor/ui/dialog.h"
#include "editor/ui/windows.h"
#include "editor/screens/settings_page.h"
#include "editor/panels/scene_tree.h"
#include "scene/scene_data.h"
#include "scene/current_scene.h"
#include "editor/panels/scene_tabs.h"
#include "editor/dialogs/close_scene.h"
#include "editor/dialogs/context_menu.h"
#include "editor/dialogs/prompt.h"
#include "editor/resource_editors/image_editor.h"
#include "editor/dialogs/file_manager.h"
#include "editor/dialogs/add_node.h"
#include "editor/panels/file_system.h"
#include "editor/panels/properties.h"
#include "editor/ui/icon_atlas.h"
#include "editor/dialogs/export.h"
#include "editor/panels/run_controls.h"
#include "editor/dialogs/ps2_network.h"
#include "editor/dialogs/emulator_select.h"
#include "editor/dialogs/project_settings_dialog.h"
#include "editor/development/2d/development_2d.h"
#include "editor/development/3d/development_3d.h"
#include "editor/development/script/code_editor.h"
#include "editor/panels/problems.h"
#include "app/app_state.h"
#include "editor/core/autosave.h"
#include <stdio.h>
#include <stdlib.h>
#include "filesystem/rebax_fs.h"
#include "project/project_file.h"
#include "project/current_project.h"
#include "project/project_workspace.h"
#include "app/engine_settings.h"
#include "editor/core/project_session.h"

#define TOOLBAR_HEIGHT 40
#define STATUS_HEIGHT 22
#define PANEL_PAD 2
#define TAB_BAR_HEIGHT 28
#define BOTTOM_MIN_H (TAB_BAR_HEIGHT + PANEL_PAD * 2 + 2)
#define SCENE_TABS_BAR_HEIGHT TAB_BAR_HEIGHT
#define CAMERA_TOP_BAR_HEIGHT TAB_BAR_HEIGHT
#define SPLITTER_THICKNESS 6
#define CAMERA_MIN_W 200
#define CAMERA_MIN_H 150
#define SCENE_TAB_PLUS_SIZE 14
#define SCENE_TAB_PLUS_MARGIN 8
#define PANEL_MOVE_DEFAULT_W 440
#define PANEL_MOVE_DEFAULT_H 270
#define PANEL_MOVE_WIDTH g_move_w
#define PANEL_MOVE_HEIGHT g_move_h
#define PANEL_MOVE_TITLEBAR 38
#define PANEL_MOVE_CLOSE_SIZE 22

typedef enum {
    SPLITTER_NONE = -1,
    SPLITTER_LEFT_RIGHT_COL,
    SPLITTER_CENTER_RIGHT_COL,
    SPLITTER_LEFT_INNER,
    SPLITTER_RIGHT_INNER,
    SPLITTER_CAMERA_BOTTOM
} splitter_id_t;

typedef enum { PANEL_SCENE, PANEL_FILES, PANEL_PROPERTIES, PANEL_COUNT } editor_panel_t;
typedef enum {
    PANEL_REGION_LEFT_TOP,
    PANEL_REGION_RIGHT_TOP,
    PANEL_REGION_LEFT_BOTTOM,
    PANEL_REGION_RIGHT_BOTTOM,
    PANEL_REGION_COUNT
} panel_region_t;
typedef enum { CAMERA_TAB_3D, CAMERA_TAB_2D, CAMERA_TAB_SCRIPT, CAMERA_TAB_COUNT } camera_tab_t;

typedef struct { int x, y, w, h; } workspace_rect_t;

static int g_left_width = 260;
static int g_right_width = 300;
static int g_left_split_y = 300;
static int g_right_split_y = 300;
static int g_bottom_center_height = 220;
static splitter_id_t g_dragging = SPLITTER_NONE;
static splitter_id_t g_hovered_splitter = SPLITTER_NONE;
static editor_camera_mode_t g_camera_mode = EDITOR_CAMERA_MODE_3D;
static camera_tab_t g_camera_tab = CAMERA_TAB_3D;

static panel_region_t g_panel_region[PANEL_COUNT] = {
    PANEL_REGION_LEFT_TOP, PANEL_REGION_LEFT_BOTTOM, PANEL_REGION_RIGHT_TOP
};
static int g_region_active[PANEL_REGION_COUNT] = {
    PANEL_SCENE, PANEL_PROPERTIES, PANEL_FILES, -1
};
static int g_move_panel = -1;
static int g_move_w = PANEL_MOVE_DEFAULT_W, g_move_h = PANEL_MOVE_DEFAULT_H;
static ui_dialog_drag_t g_move_drag;
static int move_dialog_is_open(void) { return g_move_panel >= 0; }
static void update_move_dialog(int window_w, int window_h);
static void draw_move_dialog(int window_w, int window_h);
static ui_window_t g_move_win = UI_WINDOW_INIT(move_dialog_is_open, update_move_dialog, draw_move_dialog);

static ui_tabs_t g_scene_tabs;
static ui_tabs_t g_camera_tabs;
static ui_tabs_t g_region_tabs[PANEL_REGION_COUNT];
static ui_tab_item_t g_scene_tab_items[SCENE_TABS_MAX];
static char g_scene_tab_labels[SCENE_TABS_MAX][160];
static ui_tab_item_t g_camera_tab_items[CAMERA_TAB_COUNT] = {
    {"3D", 0}, {"2D", 0}, {"Script", 0}
};
static ui_tab_item_t g_region_tab_items[PANEL_REGION_COUNT][PANEL_COUNT];
static int g_region_tab_panels[PANEL_REGION_COUNT][PANEL_COUNT];
static int g_region_tab_count[PANEL_REGION_COUNT];
static const char *g_panel_labels[PANEL_COUNT] = { "Scene", "Files", "Properties" };

#define TOOLBAR_MENU_ITEM_COUNT 4
static const char *g_toolbar_menu_labels[TOOLBAR_MENU_ITEM_COUNT] = {
    "Export", "Project Settings", "Projects", "Editor Settings"
};
static window_texture_t *g_toolbar_menu_tex[TOOLBAR_MENU_ITEM_COUNT];
static int g_toolbar_menu_w[TOOLBAR_MENU_ITEM_COUNT];
static int g_toolbar_menu_h[TOOLBAR_MENU_ITEM_COUNT];
static int g_toolbar_menu_hovered = -1;

static window_texture_t *g_move_title_tex = NULL;
static int g_move_title_w = 0, g_move_title_h = 0;
static window_texture_t *g_move_label_tex[PANEL_REGION_COUNT];
static int g_move_label_w[PANEL_REGION_COUNT], g_move_label_h[PANEL_REGION_COUNT];
static const char *g_move_region_labels[PANEL_REGION_COUNT] = {
    "Top left", "Top right", "Bottom left", "Bottom right"
};
static int g_ui_ready = 0;
#define STATUS_PARTS 4
static window_texture_t *g_status_tex[STATUS_PARTS];
static char g_status_cache[800];
static int g_status_w[STATUS_PARTS], g_status_h[STATUS_PARTS];
static window_texture_t *g_brand_tex = NULL;
static int g_brand_w, g_brand_h;
static float g_toolbar_anim[8];

static void ensure_ui_ready(void) {
    if (g_ui_ready) return;
    g_ui_ready = 1;
    ui_tabs_style_t tabs_style = ui_tabs_default_style();
    tabs_style.height = TAB_BAR_HEIGHT;
    ui_tabs_init(&g_scene_tabs, SCENE_TABS_MAX, &tabs_style);
    ui_tabs_style_t camera_style = tabs_style;
    camera_style.flat = 1;
    camera_style.height = CAMERA_TOP_BAR_HEIGHT;
    ui_tabs_init(&g_camera_tabs, CAMERA_TAB_COUNT, &camera_style);
    for (int i = 0; i < PANEL_REGION_COUNT; i++) ui_tabs_init(&g_region_tabs[i], PANEL_COUNT, &tabs_style);

    g_brand_tex = ui_make_text_texture("Rebax", FONT_WEIGHT_BOLD, 16, &g_brand_w, &g_brand_h);
    for (int i = 0; i < TOOLBAR_MENU_ITEM_COUNT; i++) {
        g_toolbar_menu_tex[i] = ui_make_text_texture(g_toolbar_menu_labels[i], FONT_WEIGHT_REGULAR, 13,
                                                      &g_toolbar_menu_w[i], &g_toolbar_menu_h[i]);
    }
    g_move_title_tex = ui_make_text_texture("Move panel", FONT_WEIGHT_BOLD, 17,
                                            &g_move_title_w, &g_move_title_h);
    for (int i = 0; i < PANEL_REGION_COUNT; i++) {
        g_move_label_tex[i] = ui_make_text_texture(g_move_region_labels[i], FONT_WEIGHT_REGULAR, 14,
                                                    &g_move_label_w[i], &g_move_label_h[i]);
    }
}

void editor_workspace_set_camera_mode(editor_camera_mode_t mode) {
    g_camera_mode = mode;
    g_camera_tab = (mode == EDITOR_CAMERA_MODE_3D) ? CAMERA_TAB_3D : CAMERA_TAB_2D;
}

void editor_workspace_activate_script(void) {
    g_camera_tab = CAMERA_TAB_SCRIPT;
    code_editor_set_active(1);
}

static const char PANEL_LEFT_KEY[] = "panel_left";
static const char PANEL_RIGHT_KEY[] = "panel_right";
static const char PANEL_LEFT_SPLIT_KEY[] = "panel_left_split";
static const char PANEL_RIGHT_SPLIT_KEY[] = "panel_right_split";
static const char PANEL_BOTTOM_KEY[] = "panel_bottom";

static int panel_value(const char *key, int fallback) {
    int value = engine_settings_get_int(key, fallback);
    return value >= 0 && value < 4000 ? value : fallback;
}

static void panels_restore(void) {
    g_left_width = panel_value(PANEL_LEFT_KEY, g_left_width);
    g_right_width = panel_value(PANEL_RIGHT_KEY, g_right_width);
    g_left_split_y = panel_value(PANEL_LEFT_SPLIT_KEY, g_left_split_y);
    g_right_split_y = panel_value(PANEL_RIGHT_SPLIT_KEY, g_right_split_y);
    g_bottom_center_height = panel_value(PANEL_BOTTOM_KEY, g_bottom_center_height);
}

static void panels_save(void) {
    int changed = 0;
    changed |= engine_settings_put_int(PANEL_LEFT_KEY, g_left_width);
    changed |= engine_settings_put_int(PANEL_RIGHT_KEY, g_right_width);
    changed |= engine_settings_put_int(PANEL_LEFT_SPLIT_KEY, g_left_split_y);
    changed |= engine_settings_put_int(PANEL_RIGHT_SPLIT_KEY, g_right_split_y);
    changed |= engine_settings_put_int(PANEL_BOTTOM_KEY, g_bottom_center_height);
    if (changed) engine_settings_save();
}

static unsigned hash_text(unsigned v, const char *text) {
    for (; text != NULL && *text; text++) v = v * 131u + (unsigned char)*text;
    return v;
}

static unsigned layout_signature(void) {
    unsigned v = (unsigned)g_left_width * 31u + (unsigned)g_right_width;
    v = v * 31u + (unsigned)g_left_split_y;
    v = v * 31u + (unsigned)g_right_split_y;
    v = v * 31u + (unsigned)g_bottom_center_height;
    v = v * 31u + (unsigned)g_camera_tab;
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
    panels_save();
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
    project_workspace_set_tab((int)g_camera_tab);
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
    if (!current_project_is_open()) return;
    restore_scenes();
    restore_scripts();
    int tab = project_workspace_tab();
    if (tab == CAMERA_TAB_SCRIPT && code_editor_doc_count() > 0) {
        g_camera_tab = CAMERA_TAB_SCRIPT;
        code_editor_set_active(1);
    } else if (tab == CAMERA_TAB_2D) {
        editor_workspace_set_camera_mode(EDITOR_CAMERA_MODE_2D);
    } else if (tab == CAMERA_TAB_3D) {
        editor_workspace_set_camera_mode(EDITOR_CAMERA_MODE_3D);
    }
    editor_workspace_layout_save();
}

static void layout_tick(void) {
    if (!current_project_is_open()) return;
    unsigned sig = layout_signature();
    if (sig == g_layout_saved_sig) { g_layout_pending = 0; return; }
    if (!g_layout_pending || g_dragging != SPLITTER_NONE) { g_layout_pending = 1; g_layout_changed_tick = window_ticks(); return; }
    if (window_ticks() - g_layout_changed_tick > 800u) editor_workspace_layout_save();
}

static int column_height(int window_h) {
    int h = window_h - TOOLBAR_HEIGHT - STATUS_HEIGHT;
    return h > 0 ? h : 0;
}

typedef struct {
    int x, w, top_y, top_h, scene_y, camera_y, view_y, view_h, bottom_y, bottom_h;
} center_geo_t;

static void center_geometry(int window_w, int window_h, center_geo_t *g) {
    int col_h = column_height(window_h);
    int camera_h = col_h - g_bottom_center_height;
    g->x = g_left_width + PANEL_PAD;
    g->w = window_w - g_left_width - g_right_width - PANEL_PAD * 2;
    g->top_y = TOOLBAR_HEIGHT + PANEL_PAD;
    g->top_h = camera_h - PANEL_PAD * 2;
    g->scene_y = g->top_y;
    g->camera_y = g->scene_y + SCENE_TABS_BAR_HEIGHT;
    g->view_y = g->camera_y + CAMERA_TOP_BAR_HEIGHT;
    g->view_h = g->top_y + g->top_h - 1 - g->view_y;
    g->bottom_y = TOOLBAR_HEIGHT + camera_h + PANEL_PAD;
    g->bottom_h = g_bottom_center_height - PANEL_PAD * 2;
}

static void toolbar_layout(int window_w, int out_x[TOOLBAR_MENU_ITEM_COUNT]) {
    int x = window_w - 16;
    for (int i = 0; i < TOOLBAR_MENU_ITEM_COUNT; i++) {
        x -= g_toolbar_menu_w[i];
        out_x[i] = x;
        x -= 24;
    }
}

static void workspace_host_rect(panel_region_t region, int window_w, int window_h, workspace_rect_t *out) {
    int col_top = TOOLBAR_HEIGHT;
    int col_h = column_height(window_h);
    int right_x = window_w - g_right_width;
    workspace_rect_t r;
    switch (region) {
        case PANEL_REGION_LEFT_TOP:
            r = (workspace_rect_t){0, col_top, g_left_width, g_left_split_y};
            break;
        case PANEL_REGION_RIGHT_TOP:
            r = (workspace_rect_t){right_x, col_top, g_right_width, g_right_split_y};
            break;
        case PANEL_REGION_LEFT_BOTTOM:
            r = (workspace_rect_t){0, col_top + g_left_split_y, g_left_width, col_h - g_left_split_y};
            break;
        default:
            r = (workspace_rect_t){right_x, col_top + g_right_split_y, g_right_width, col_h - g_right_split_y};
            break;
    }
    *out = (workspace_rect_t){r.x + PANEL_PAD, r.y + PANEL_PAD, r.w - PANEL_PAD * 2, r.h - PANEL_PAD * 2};
}

static int first_panel_in_region(panel_region_t region) {
    for (int panel = 0; panel < PANEL_COUNT; panel++) if (g_panel_region[panel] == region) return panel;
    return -1;
}

static void build_region_tabs(panel_region_t region) {
    int count = 0;
    int selected = -1;
    for (int panel = 0; panel < PANEL_COUNT; panel++) {
        if (g_panel_region[panel] != region) continue;
        g_region_tab_items[region][count].label = g_panel_labels[panel];
        g_region_tab_items[region][count].closable = 0;
        g_region_tab_panels[region][count] = panel;
        if (g_region_active[region] == panel) selected = count;
        count++;
    }
    if (selected < 0 && count > 0) {
        selected = 0;
        g_region_active[region] = g_region_tab_panels[region][0];
    }
    g_region_tab_count[region] = count;
    ui_tabs_set_items(&g_region_tabs[region], g_region_tab_items[region], count);
    ui_tabs_set_selected(&g_region_tabs[region], selected);
}

static void update_active_panel(editor_panel_t panel, const workspace_rect_t *host) {
    int body_y = host->y + TAB_BAR_HEIGHT;
    int body_h = host->h - TAB_BAR_HEIGHT - 1;
    int body_x = host->x + 1, body_w = host->w - 2;
    if (body_h <= 0 || body_w <= 0) return;
    if (panel == PANEL_SCENE) scene_tree_panel_update(body_x, body_y, body_w, body_h);
    else if (panel == PANEL_FILES) file_system_panel_update(body_x, body_y, body_w, body_h);
    else properties_panel_update(body_x, body_y, body_w, body_h);
}

static void draw_active_panel(editor_panel_t panel, const workspace_rect_t *host) {
    int body_y = host->y + TAB_BAR_HEIGHT;
    int body_h = host->h - TAB_BAR_HEIGHT - 1;
    int body_x = host->x + 1, body_w = host->w - 2;
    if (body_h <= 0 || body_w <= 0) return;
    if (panel == PANEL_SCENE) scene_tree_panel_draw(body_x, body_y, body_w, body_h);
    else if (panel == PANEL_FILES) file_system_panel_draw(body_x, body_y, body_w, body_h);
    else properties_panel_draw(body_x, body_y, body_w, body_h);
}

static int update_host_region(panel_region_t region, int window_w, int window_h) {
    workspace_rect_t host;
    workspace_host_rect(region, window_w, window_h, &host);
    build_region_tabs(region);
    ui_tabs_update(&g_region_tabs[region], host.x, host.y, host.w);
    int clicked = ui_tabs_clicked_index(&g_region_tabs[region]);
    if (clicked >= 0 && clicked < g_region_tab_count[region]) {
        int panel = g_region_tab_panels[region][clicked];
        if (panel == g_region_active[region]) {
            g_move_panel = panel;
            ui_dialog_drag_reset(&g_move_drag);
            ui_windows_show(&g_move_win);
            return 1;
        }
        g_region_active[region] = panel;
    }
    if (g_region_active[region] >= 0) update_active_panel((editor_panel_t)g_region_active[region], &host);
    return 0;
}

static void draw_host_region(panel_region_t region, int window_w, int window_h) {
    workspace_rect_t host;
    workspace_host_rect(region, window_w, window_h, &host);
    ui_layout_draw_panel(host.x, host.y, host.w, host.h, TAB_BAR_HEIGHT);
    build_region_tabs(region);
    ui_tabs_draw(&g_region_tabs[region], host.x, host.y, host.w);
    if (g_region_active[region] >= 0) draw_active_panel((editor_panel_t)g_region_active[region], &host);
}

static void move_panel_to(editor_panel_t panel, panel_region_t target) {
    panel_region_t old = g_panel_region[panel];
    if (old == target) return;
    g_panel_region[panel] = target;
    g_region_active[target] = panel;
    if (g_region_active[old] == (int)panel) g_region_active[old] = first_panel_in_region(old);
}

static void panel_move_choice_rect(panel_region_t region, int dx, int dy, workspace_rect_t *out) {
    const int cell_w = 112;
    const int cell_h = 56;
    const int gap = 8;
    const int grid_x = dx + (PANEL_MOVE_WIDTH - 352) / 2;
    const int grid_y = dy + 82;
    int column = (region == PANEL_REGION_RIGHT_TOP || region == PANEL_REGION_RIGHT_BOTTOM) ? 2 : 0;
    int row = (region == PANEL_REGION_LEFT_BOTTOM || region == PANEL_REGION_RIGHT_BOTTOM) ? 1 : 0;
    *out = (workspace_rect_t){grid_x + column * (cell_w + gap),
                              grid_y + row * (cell_h + gap), cell_w, cell_h};
}

static void update_move_dialog(int window_w, int window_h) {
    int dx, dy;
    ui_dialog_place(&g_move_drag, 1, window_w, window_h, PANEL_MOVE_DEFAULT_W, PANEL_MOVE_DEFAULT_H, PANEL_MOVE_DEFAULT_W, PANEL_MOVE_DEFAULT_H, PANEL_MOVE_TITLEBAR, 1, &dx, &dy, &g_move_w, &g_move_h);
    int mx = window_mouse_x(), my = window_mouse_y();
    int close_x = dx + PANEL_MOVE_WIDTH - 16 - PANEL_MOVE_CLOSE_SIZE;
    int close_y = dy + (PANEL_MOVE_TITLEBAR - PANEL_MOVE_CLOSE_SIZE) / 2;
    if (window_mouse_left_just_pressed() && ui_dialog_close_button_hit(mx, my, close_x, close_y, PANEL_MOVE_CLOSE_SIZE)) {
        g_move_panel = -1;
        return;
    }
    if (!window_mouse_left_just_pressed()) return;
    for (int region = 0; region < PANEL_REGION_COUNT; region++) {
        workspace_rect_t choice;
        panel_move_choice_rect((panel_region_t)region, dx, dy, &choice);
        if (ui_point_in_rect(mx, my, choice.x, choice.y, choice.w, choice.h) &&
            g_panel_region[g_move_panel] != (panel_region_t)region) {
            move_panel_to((editor_panel_t)g_move_panel, (panel_region_t)region);
            g_move_panel = -1;
            return;
        }
    }
}

static void draw_move_dialog(int window_w, int window_h) {
    if (g_move_panel < 0) return;
    int dx, dy;
    ui_dialog_place(&g_move_drag, 0, window_w, window_h, PANEL_MOVE_DEFAULT_W, PANEL_MOVE_DEFAULT_H, PANEL_MOVE_DEFAULT_W, PANEL_MOVE_DEFAULT_H, PANEL_MOVE_TITLEBAR, 1, &dx, &dy, &g_move_w, &g_move_h);
    ui_dialog_draw_backdrop(window_w, window_h);
    ui_dialog_draw_frame(dx, dy, PANEL_MOVE_WIDTH, PANEL_MOVE_HEIGHT);
    ui_dialog_draw_title_left(g_move_title_tex, g_move_title_w, g_move_title_h,
                              dx, dy, PANEL_MOVE_TITLEBAR, 16);
    ui_dialog_draw_close_button(dx + PANEL_MOVE_WIDTH - 16 - PANEL_MOVE_CLOSE_SIZE,
                                dy + (PANEL_MOVE_TITLEBAR - PANEL_MOVE_CLOSE_SIZE) / 2,
                                PANEL_MOVE_CLOSE_SIZE);

    const int cell_w = 112;
    const int cell_h = 56;
    const int gap = 8;
    const int grid_x = dx + (PANEL_MOVE_WIDTH - 352) / 2;
    const int grid_y = dy + 82;
    for (int row = 0; row < 2; row++) {
        for (int column = 0; column < 3; column++) {
            int x = grid_x + column * (cell_w + gap);
            int y = grid_y + row * (cell_h + gap);
            if (column == 1) {
                window_fill_rect(x, y, cell_w, cell_h,
                                 UI_COLOR_BLACK_MUTED.r, UI_COLOR_BLACK_MUTED.g, UI_COLOR_BLACK_MUTED.b);
                continue;
            }
            panel_region_t region = (row == 0)
                ? (column == 0 ? PANEL_REGION_LEFT_TOP : PANEL_REGION_RIGHT_TOP)
                : (column == 0 ? PANEL_REGION_LEFT_BOTTOM : PANEL_REGION_RIGHT_BOTTOM);
            int selected = (g_panel_region[g_move_panel] == region);
            const ui_color_t *color = selected ? &UI_COLOR_BUTTON_BLUE : &UI_COLOR_GRAY_MUTED;
            window_fill_rect(x, y, cell_w, cell_h, color->r, color->g, color->b);
            if (g_move_label_tex[region] != NULL) {
                window_draw_texture(g_move_label_tex[region],
                                    x + (cell_w - g_move_label_w[region]) / 2,
                                    y + (cell_h - g_move_label_h[region]) / 2,
                                    g_move_label_w[region], g_move_label_h[region]);
            }
        }
    }
}

static int scene_plus_x(const center_geo_t *g) {
    int limit = g->x + g->w - SCENE_TAB_PLUS_MARGIN - SCENE_TAB_PLUS_SIZE;
    int x = ui_tabs_end_x(&g_scene_tabs, g->x, g->w - SCENE_TAB_PLUS_SIZE - SCENE_TAB_PLUS_MARGIN * 2) + 4;
    return x < limit ? x : limit;
}

static void build_scene_tabs(void) {
    int count = scene_tabs_count();
    for (int i = 0; i < count && i < SCENE_TABS_MAX; i++) {
        snprintf(g_scene_tab_labels[i], sizeof(g_scene_tab_labels[i]), "%s%s",
                 scene_tabs_get_display_name(i), scene_tabs_get_dirty(i) ? " *" : "");
        g_scene_tab_items[i].label = g_scene_tab_labels[i];
        g_scene_tab_items[i].closable = 1;
    }
    ui_tabs_set_items(&g_scene_tabs, g_scene_tab_items, count);
    ui_tabs_set_selected(&g_scene_tabs, scene_tabs_active_index());
}

static void on_scene_close_save_picked(const char *picked_path, void *user_data) {
    int tab_index = *(int *)user_data;
    if (picked_path != NULL) {
        if (current_scene_save_as(picked_path)) scene_tabs_close(tab_index);
    }
    free(user_data);
}

static void apply_close_scene_result(close_scene_result_t result, int tab_index) {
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
                file_manager_open_save(FILE_MANAGER_ROOT_SCENES, name, on_scene_close_save_picked, saved_index);
            }
        }
    }
}

static void request_close_scene_tab(int index) {
    if (scene_tabs_get_dirty(index)) {
        scene_tabs_switch_to(index);
        close_scene_dialog_open(index);
    } else {
        scene_tabs_close(index);
    }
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
    int col_h = column_height(window_h);
    int max_side = window_w - CAMERA_MIN_W;
    g_left_split_y = clamp_split(g_left_split_y, col_h);
    g_right_split_y = clamp_split(g_right_split_y, col_h);
    if (g_bottom_center_height < BOTTOM_MIN_H) g_bottom_center_height = BOTTOM_MIN_H;
    if (g_left_width + g_right_width > max_side && max_side > 0) {
        int excess = g_left_width + g_right_width - max_side;
        int from_left = excess / 2;
        g_left_width -= from_left;
        g_right_width -= excess - from_left;
        if (g_left_width < 0) g_left_width = 0;
        if (g_right_width < 0) g_right_width = 0;
    }
}

static void update_splitters(int window_w, int window_h, int mx, int my) {
    int col_top = TOOLBAR_HEIGHT, col_h = column_height(window_h);
    int right_x = window_w - g_right_width;
    int center_x = g_left_width, center_w = window_w - g_left_width - g_right_width;
    int left_inner_y = col_top + g_left_split_y;
    int right_inner_y = col_top + g_right_split_y;
    int camera_bottom_y = col_top + col_h - g_bottom_center_height;
    if (g_dragging != SPLITTER_NONE) g_hovered_splitter = g_dragging;
    else {
        g_hovered_splitter = SPLITTER_NONE;
        if (ui_point_in_rect(mx, my, g_left_width - SPLITTER_THICKNESS / 2, col_top, SPLITTER_THICKNESS, col_h)) g_hovered_splitter = SPLITTER_LEFT_RIGHT_COL;
        else if (ui_point_in_rect(mx, my, right_x - SPLITTER_THICKNESS / 2, col_top, SPLITTER_THICKNESS, col_h)) g_hovered_splitter = SPLITTER_CENTER_RIGHT_COL;
        else if (ui_point_in_rect(mx, my, 0, left_inner_y - SPLITTER_THICKNESS / 2, g_left_width - SPLITTER_THICKNESS / 2, SPLITTER_THICKNESS)) g_hovered_splitter = SPLITTER_LEFT_INNER;
        else if (ui_point_in_rect(mx, my, right_x + SPLITTER_THICKNESS / 2, right_inner_y - SPLITTER_THICKNESS / 2, g_right_width - SPLITTER_THICKNESS / 2, SPLITTER_THICKNESS)) g_hovered_splitter = SPLITTER_RIGHT_INNER;
        else if (ui_point_in_rect(mx, my, center_x + SPLITTER_THICKNESS / 2, camera_bottom_y - SPLITTER_THICKNESS / 2, center_w - SPLITTER_THICKNESS, SPLITTER_THICKNESS)) g_hovered_splitter = SPLITTER_CAMERA_BOTTOM;
    }
    if (g_hovered_splitter == SPLITTER_LEFT_RIGHT_COL || g_hovered_splitter == SPLITTER_CENTER_RIGHT_COL) window_set_cursor(1);
    else if (g_hovered_splitter != SPLITTER_NONE) window_set_cursor(2);
    if (g_dragging == SPLITTER_NONE && window_mouse_left_just_pressed()) g_dragging = g_hovered_splitter;
    if (!window_mouse_left_down()) g_dragging = SPLITTER_NONE;
    switch (g_dragging) {
        case SPLITTER_LEFT_RIGHT_COL: {
            int max_w = window_w - g_right_width - CAMERA_MIN_W;
            g_left_width = mx; if (g_left_width < 0) g_left_width = 0; if (g_left_width > max_w) g_left_width = max_w > 0 ? max_w : 0; break;
        }
        case SPLITTER_CENTER_RIGHT_COL: {
            int max_w = window_w - g_left_width - CAMERA_MIN_W;
            g_right_width = window_w - mx; if (g_right_width < 0) g_right_width = 0; if (g_right_width > max_w) g_right_width = max_w > 0 ? max_w : 0; break;
        }
        case SPLITTER_LEFT_INNER: g_left_split_y = clamp_split(my - col_top, col_h); break;
        case SPLITTER_RIGHT_INNER: g_right_split_y = clamp_split(my - col_top, col_h); break;
        case SPLITTER_CAMERA_BOTTOM: {
            int max_h = col_h - CAMERA_MIN_H - SCENE_TABS_BAR_HEIGHT - CAMERA_TOP_BAR_HEIGHT;
            g_bottom_center_height = col_top + col_h - my; if (g_bottom_center_height < BOTTOM_MIN_H) g_bottom_center_height = BOTTOM_MIN_H;
            if (g_bottom_center_height > max_h) g_bottom_center_height = max_h > 0 ? max_h : 0;
            break;
        }
        default: break;
    }
}

void editor_workspace_update(int window_w, int window_h) {
    static int scene_system_initialized = 0;
    ensure_ui_ready();
    fit_layout(window_w, window_h);
    if (!scene_system_initialized) { scene_system_initialized = 1; panels_restore(); }
    autosave_update();
    layout_tick();

    int run_menu_was_open = run_controls_menu_is_open();
    run_controls_update(window_w);
    if (run_menu_was_open) return;
    int mx = window_mouse_x(), my = window_mouse_y();
    int toolbar_x[TOOLBAR_MENU_ITEM_COUNT];
    toolbar_layout(window_w, toolbar_x);
    g_toolbar_menu_hovered = -1;
    for (int i = 0; i < TOOLBAR_MENU_ITEM_COUNT; i++) {
        if (ui_point_in_rect(mx, my, toolbar_x[i] - 10, 7, g_toolbar_menu_w[i] + 20, TOOLBAR_HEIGHT - 14)) {
            g_toolbar_menu_hovered = i;
            if (i == 0 && window_mouse_left_just_pressed()) { export_dialog_open(); return; }
            if (i == 1 && window_mouse_left_just_pressed()) { project_settings_dialog_open(); return; }
            if (i == 3 && window_mouse_left_just_pressed()) { settings_page_open(); app_state_open_settings(APP_SCREEN_EDITOR); return; }
            if (i == 2 && window_mouse_left_just_pressed()) { export_dialog_shutdown(); project_settings_dialog_shutdown(); project_session_close(); app_state_set_screen(APP_SCREEN_PROJECT_CENTER); return; }
        }
    }

    center_geo_t g;
    center_geometry(window_w, window_h, &g);
    build_scene_tabs();
    ui_tabs_update(&g_scene_tabs, g.x, g.scene_y, g.w - SCENE_TAB_PLUS_SIZE - SCENE_TAB_PLUS_MARGIN * 2);
    int close_tab = ui_tabs_close_clicked_index(&g_scene_tabs);
    if (close_tab >= 0) { request_close_scene_tab(close_tab); return; }
    int clicked_tab = ui_tabs_clicked_index(&g_scene_tabs);
    if (clicked_tab >= 0 && clicked_tab != scene_tabs_active_index()) scene_tabs_switch_to(clicked_tab);
    int plus_x = scene_plus_x(&g);
    if (ui_point_in_rect(mx, my, plus_x - 3, g.scene_y + 3, SCENE_TAB_PLUS_SIZE + 6, SCENE_TAB_PLUS_SIZE + 6) &&
        window_mouse_left_just_pressed()) scene_tabs_new();

    if (g_camera_tab != CAMERA_TAB_SCRIPT) code_editor_set_active(0);
    if (update_host_region(PANEL_REGION_LEFT_TOP, window_w, window_h)) return;
    if (update_host_region(PANEL_REGION_RIGHT_TOP, window_w, window_h)) return;
    if (update_host_region(PANEL_REGION_LEFT_BOTTOM, window_w, window_h)) return;
    if (update_host_region(PANEL_REGION_RIGHT_BOTTOM, window_w, window_h)) return;

    ui_tabs_set_items(&g_camera_tabs, g_camera_tab_items, CAMERA_TAB_COUNT);
    ui_tabs_set_selected(&g_camera_tabs, g_camera_tab);
    ui_tabs_update(&g_camera_tabs, g.x, g.camera_y, g.w);
    int camera_clicked = ui_tabs_clicked_index(&g_camera_tabs);
    if (camera_clicked >= 0) {
        g_camera_tab = (camera_tab_t)camera_clicked;
        if (g_camera_tab == CAMERA_TAB_3D) g_camera_mode = EDITOR_CAMERA_MODE_3D;
        else if (g_camera_tab == CAMERA_TAB_2D) g_camera_mode = EDITOR_CAMERA_MODE_2D;
        else code_editor_set_active(1);
    }

    int vx = g.x + 1, vw = g.w - 2;
    if (g_camera_tab == CAMERA_TAB_SCRIPT) {
        code_editor_set_active(1);
        code_editor_update(vx, g.view_y, vw, g.view_h);
    } else {
        if (g_camera_mode == EDITOR_CAMERA_MODE_3D) development_3d_update(vx, g.view_y, vw, g.view_h);
        else development_2d_update(vx, g.view_y, vw, g.view_h);
    }
    problems_update(g.x, g.bottom_y, g.w, g.bottom_h, TAB_BAR_HEIGHT);
    update_splitters(window_w, window_h, mx, my);
}

static ui_splitter_visual_t splitter_visual(splitter_id_t id) {
    if (g_dragging == id) return UI_SPLITTER_ACTIVE;
    if (g_hovered_splitter == id) return UI_SPLITTER_HOVER;
    return UI_SPLITTER_IDLE;
}

void editor_workspace_draw(int window_w, int window_h) {
    ensure_ui_ready();
    fit_layout(window_w, window_h);
    int col_top = TOOLBAR_HEIGHT, col_h = column_height(window_h);
    int right_x = window_w - g_right_width;
    int center_x = g_left_width, center_w = window_w - g_left_width - g_right_width;
    int camera_h = col_h - g_bottom_center_height;
    center_geo_t g;
    center_geometry(window_w, window_h, &g);

    window_clear(UI_RGB(UI_COLOR_BLACK_MUTED));
    window_fill_rect(0, 0, window_w, TOOLBAR_HEIGHT, UI_RGB(UI_COLOR_HEADER));
    window_fill_rect(0, TOOLBAR_HEIGHT - 1, window_w, 1, UI_RGB(UI_COLOR_SURFACE_BORDER));
    ui_kit_fill_corners(14, (TOOLBAR_HEIGHT - 14) / 2, 14, 14, 4, 1, 1, UI_RGB(UI_COLOR_ACCENT_BRIGHT), 255);
    ui_kit_fill_corners(18, (TOOLBAR_HEIGHT - 14) / 2 + 4, 6, 6, 2, 1, 1, UI_RGB(UI_COLOR_HEADER), 255);
    if (g_brand_tex != NULL) window_draw_texture_tinted(g_brand_tex, 36, (TOOLBAR_HEIGHT - g_brand_h) / 2, g_brand_w, g_brand_h, UI_RGB(UI_COLOR_TEXT_BRIGHT));
    int toolbar_x[TOOLBAR_MENU_ITEM_COUNT];
    toolbar_layout(window_w, toolbar_x);
    for (int i = 0; i < TOOLBAR_MENU_ITEM_COUNT; i++) if (g_toolbar_menu_tex[i] != NULL) {
        g_toolbar_anim[i] = ui_kit_approach(g_toolbar_anim[i], i == g_toolbar_menu_hovered ? 1.0f : 0.0f, 9.0f);
        float level = g_toolbar_anim[i];
        if (level > 0.01f) ui_kit_fill_corners(toolbar_x[i] - 10, 7, g_toolbar_menu_w[i] + 20, TOOLBAR_HEIGHT - 14, 6, 1, 1, UI_RGB(UI_COLOR_SURFACE_CONTROL), (int)(level * 255));
        unsigned char tint = (unsigned char)(0x9C + level * 0x56);
        window_draw_texture_tinted(g_toolbar_menu_tex[i], toolbar_x[i],
                                   (TOOLBAR_HEIGHT - g_toolbar_menu_h[i]) / 2,
                                   g_toolbar_menu_w[i], g_toolbar_menu_h[i], tint, tint, tint);
    }
    run_controls_draw(window_w);

    draw_host_region(PANEL_REGION_LEFT_TOP, window_w, window_h);
    draw_host_region(PANEL_REGION_RIGHT_TOP, window_w, window_h);
    draw_host_region(PANEL_REGION_LEFT_BOTTOM, window_w, window_h);
    draw_host_region(PANEL_REGION_RIGHT_BOTTOM, window_w, window_h);
    ui_layout_draw_panel(g.x, g.bottom_y, g.w, g.bottom_h, TAB_BAR_HEIGHT);
    problems_draw(g.x, g.bottom_y, g.w, g.bottom_h, TAB_BAR_HEIGHT);

    ui_layout_draw_panel(g.x, g.top_y, g.w, g.top_h, SCENE_TABS_BAR_HEIGHT);
    ui_tabs_draw(&g_scene_tabs, g.x, g.scene_y, g.w - SCENE_TAB_PLUS_SIZE - SCENE_TAB_PLUS_MARGIN * 2);
    int plus_x = scene_plus_x(&g);
    int plus_y = g.scene_y + (SCENE_TABS_BAR_HEIGHT - SCENE_TAB_PLUS_SIZE) / 2;
    if (ui_point_in_rect(window_mouse_x(), window_mouse_y(), plus_x - 3, g.scene_y + 3, SCENE_TAB_PLUS_SIZE + 6, SCENE_TAB_PLUS_SIZE + 6))
        ui_kit_fill_corners(plus_x - 4, plus_y - 4, SCENE_TAB_PLUS_SIZE + 8, SCENE_TAB_PLUS_SIZE + 8, 5, 1, 1, UI_RGB(UI_COLOR_SURFACE_CONTROL), 255);
    icon_atlas_draw(ICON_add, plus_x, plus_y, SCENE_TAB_PLUS_SIZE);
    window_fill_rect(g.x + 1, g.camera_y + CAMERA_TOP_BAR_HEIGHT - 1, g.w - 2, 1, UI_RGB(UI_COLOR_SURFACE_BORDER));
    ui_tabs_draw(&g_camera_tabs, g.x, g.camera_y, g.w);

    int vx = g.x + 1, vw = g.w - 2;
    if (g_camera_tab == CAMERA_TAB_SCRIPT) code_editor_draw(vx, g.view_y, vw, g.view_h);
    else if (g_camera_mode == EDITOR_CAMERA_MODE_3D) development_3d_draw(vx, g.view_y, vw, g.view_h);
    else development_2d_draw(vx, g.view_y, vw, g.view_h);
    ui_kit_mask_bottom_corners(g.x, g.top_y, g.w, g.top_h, 6);

    ui_layout_draw_splitter(g_left_width - SPLITTER_THICKNESS / 2, col_top, SPLITTER_THICKNESS, col_h, splitter_visual(SPLITTER_LEFT_RIGHT_COL));
    ui_layout_draw_splitter(right_x - SPLITTER_THICKNESS / 2, col_top, SPLITTER_THICKNESS, col_h, splitter_visual(SPLITTER_CENTER_RIGHT_COL));
    ui_layout_draw_splitter(0, col_top + g_left_split_y - SPLITTER_THICKNESS / 2, g_left_width - SPLITTER_THICKNESS / 2, SPLITTER_THICKNESS, splitter_visual(SPLITTER_LEFT_INNER));
    ui_layout_draw_splitter(right_x + SPLITTER_THICKNESS / 2, col_top + g_right_split_y - SPLITTER_THICKNESS / 2, g_right_width - SPLITTER_THICKNESS / 2, SPLITTER_THICKNESS, splitter_visual(SPLITTER_RIGHT_INNER));
    ui_layout_draw_splitter(center_x + SPLITTER_THICKNESS / 2, col_top + camera_h - SPLITTER_THICKNESS / 2, center_w - SPLITTER_THICKNESS, SPLITTER_THICKNESS, splitter_visual(SPLITTER_CAMERA_BOTTOM));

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
    if (strcmp(status, g_status_cache) != 0) {
        for (int i = 0; i < STATUS_PARTS; i++) {
            if (g_status_tex[i]) window_destroy_texture(g_status_tex[i]);
            g_status_tex[i] = parts[i] != NULL ? ui_make_text_texture(parts[i], FONT_WEIGHT_REGULAR, 10, &g_status_w[i], &g_status_h[i]) : NULL;
        }
        snprintf(g_status_cache, sizeof(g_status_cache), "%s", status);
    }
    window_fill_rect(0, window_h - STATUS_HEIGHT, window_w, STATUS_HEIGHT, UI_RGB(UI_COLOR_HEADER));
    window_fill_rect(0, window_h - STATUS_HEIGHT, window_w, 1, UI_RGB(UI_COLOR_SURFACE_BORDER));
    {
        int cursor = 12;
        for (int i = 0; i < STATUS_PARTS; i++) {
            if (g_status_tex[i] == NULL) continue;
            window_draw_texture_tinted(g_status_tex[i], cursor, window_h - STATUS_HEIGHT + (STATUS_HEIGHT - g_status_h[i]) / 2, g_status_w[i], g_status_h[i], UI_RGB(i % 2 == 0 ? UI_COLOR_TEXT_FAINT : UI_COLOR_TEXT_MUTED));
            cursor += g_status_w[i];
            if (i == 1) {
                cursor += 14;
                window_fill_rect(cursor, window_h - STATUS_HEIGHT + 5, 1, STATUS_HEIGHT - 10, UI_RGB(UI_COLOR_SURFACE_BORDER));
                cursor += 15;
            } else cursor += 6;
        }
    }

    run_controls_draw_menu(window_w);
}

void editor_workspace_poll(void) {
    close_scene_result_t result = close_scene_dialog_consume_result();
    if (result != CLOSE_SCENE_RESULT_NONE) apply_close_scene_result(result, close_scene_dialog_get_tab_index());
}

void editor_workspace_shutdown(void) {
    editor_workspace_layout_save();
    problems_shutdown();
    for (int i = 0; i < TOOLBAR_MENU_ITEM_COUNT; i++) if (g_toolbar_menu_tex[i] != NULL) window_destroy_texture(g_toolbar_menu_tex[i]);
    if (g_move_title_tex != NULL) window_destroy_texture(g_move_title_tex);
    for (int i = 0; i < STATUS_PARTS; i++) if (g_status_tex[i] != NULL) window_destroy_texture(g_status_tex[i]);
    if (g_brand_tex != NULL) window_destroy_texture(g_brand_tex);
    g_brand_tex = NULL;
    for (int i = 0; i < PANEL_REGION_COUNT; i++) if (g_move_label_tex[i] != NULL) window_destroy_texture(g_move_label_tex[i]);
    ui_tabs_shutdown(&g_scene_tabs);
    ui_tabs_shutdown(&g_camera_tabs);
    for (int i = 0; i < PANEL_REGION_COUNT; i++) ui_tabs_shutdown(&g_region_tabs[i]);
    run_controls_shutdown();
    ps2_network_dialog_shutdown();
    emulator_select_dialog_shutdown();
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
    for (int i = 0; i < STATUS_PARTS; i++) g_status_tex[i] = NULL;
    g_status_cache[0] = '\0';
}
