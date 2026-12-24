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
#include <stdio.h>

#include "app/engine_settings.h"
#include "editor/core/workspace_internal.h"
#include "editor/panels/file_system.h"
#include "editor/panels/properties.h"
#include "editor/panels/scene_tree.h"
#include "editor/ui/common.h"
#include "editor/ui/dialog.h"
#include "editor/ui/font.h"
#include "editor/ui/layout.h"
#include "editor/ui/tabs.h"
#include "editor/ui/theme.h"
#include "editor/ui/windows.h"
#include "platform/common/window.h"

#define PANEL_MOVE_DEFAULT_W 440
#define PANEL_MOVE_DEFAULT_H 270
#define PANEL_MOVE_WIDTH g_move_w
#define PANEL_MOVE_HEIGHT g_move_h
#define PANEL_MOVE_TITLEBAR 38
#define PANEL_MOVE_CLOSE_SIZE 22

typedef struct {
    const char *label;
    void (*update)(int x, int y, int w, int h);
    void (*draw)(int x, int y, int w, int h);
} panel_def_t;

static const panel_def_t g_panels[PANEL_COUNT] = {
    {"Scene", scene_tree_panel_update, scene_tree_panel_draw},
    {"Files", file_system_panel_update, file_system_panel_draw},
    {"Properties", properties_panel_update, properties_panel_draw}
};

static const char *g_region_labels[PANEL_REGION_COUNT] = {
    "Top left", "Top right", "Bottom left", "Bottom right"
};

static panel_region_t g_panel_region[PANEL_COUNT] = {
    PANEL_REGION_LEFT_TOP, PANEL_REGION_LEFT_BOTTOM, PANEL_REGION_RIGHT_TOP
};
static int g_region_active[PANEL_REGION_COUNT] = {
    PANEL_SCENE, PANEL_PROPERTIES, PANEL_FILES, -1
};

static ui_tabs_t g_region_tabs[PANEL_REGION_COUNT];
static ui_tab_item_t g_region_tab_items[PANEL_REGION_COUNT][PANEL_COUNT];
static int g_region_tab_panels[PANEL_REGION_COUNT][PANEL_COUNT];
static int g_region_tab_count[PANEL_REGION_COUNT];

static int g_move_panel = -1;
static int g_move_w = PANEL_MOVE_DEFAULT_W, g_move_h = PANEL_MOVE_DEFAULT_H;
static ui_dialog_drag_t g_move_drag;
static window_texture_t *g_move_title_tex = NULL;
static int g_move_title_w = 0, g_move_title_h = 0;
static window_texture_t *g_move_label_tex[PANEL_REGION_COUNT];
static int g_move_label_w[PANEL_REGION_COUNT], g_move_label_h[PANEL_REGION_COUNT];
static unsigned g_revision_seen = 0;
static int g_textures_ready = 0;

static int move_dialog_is_open(void) { return g_move_panel >= 0; }
static void update_move_dialog(int window_w, int window_h);
static void draw_move_dialog(int window_w, int window_h);
static ui_window_t g_move_win = UI_WINDOW_INIT(move_dialog_is_open, update_move_dialog, draw_move_dialog);

static void destroy_textures(void) {
    if (g_move_title_tex != NULL) window_destroy_texture(g_move_title_tex);
    g_move_title_tex = NULL;
    for (int i = 0; i < PANEL_REGION_COUNT; i++) {
        if (g_move_label_tex[i] != NULL) window_destroy_texture(g_move_label_tex[i]);
        g_move_label_tex[i] = NULL;
    }
    g_textures_ready = 0;
}

static void ensure_textures(void) {
    if (g_textures_ready && g_revision_seen == ui_theme_revision()) return;
    destroy_textures();
    g_textures_ready = 1;
    g_revision_seen = ui_theme_revision();
    g_move_title_tex = ui_make_text_texture("Move panel", FONT_WEIGHT_BOLD, 17, &g_move_title_w, &g_move_title_h);
    for (int i = 0; i < PANEL_REGION_COUNT; i++)
        g_move_label_tex[i] = ui_make_text_texture(g_region_labels[i], FONT_WEIGHT_REGULAR, 14, &g_move_label_w[i], &g_move_label_h[i]);
}

void editor_workspace_panels_init(const ui_tabs_style_t *style) {
    for (int i = 0; i < PANEL_REGION_COUNT; i++) ui_tabs_init(&g_region_tabs[i], PANEL_COUNT, style);
}

void editor_workspace_panels_shutdown(void) {
    destroy_textures();
    for (int i = 0; i < PANEL_REGION_COUNT; i++) ui_tabs_shutdown(&g_region_tabs[i]);
}

void editor_workspace_panels_save_arrangement(void) {
    char key[32];
    int changed = 0;
    for (int i = 0; i < PANEL_COUNT; i++) {
        snprintf(key, sizeof(key), "panel_region_%d", i);
        changed |= engine_settings_put_int(key, (int)g_panel_region[i]);
    }
    for (int i = 0; i < PANEL_REGION_COUNT; i++) {
        snprintf(key, sizeof(key), "panel_active_%d", i);
        changed |= engine_settings_put_int(key, g_region_active[i] + 1);
    }
    if (changed) engine_settings_save();
}

void editor_workspace_panels_restore_arrangement(void) {
    char key[32];
    panel_region_t regions[PANEL_COUNT];
    int active[PANEL_REGION_COUNT];
    for (int i = 0; i < PANEL_COUNT; i++) {
        snprintf(key, sizeof(key), "panel_region_%d", i);
        int value = engine_settings_get_int(key, -1);
        if (value < 0 || value >= PANEL_REGION_COUNT) return;
        regions[i] = (panel_region_t)value;
    }
    for (int i = 0; i < PANEL_REGION_COUNT; i++) {
        snprintf(key, sizeof(key), "panel_active_%d", i);
        int value = engine_settings_get_int(key, 0) - 1;
        if (value < -1 || value >= PANEL_COUNT) return;
        active[i] = value;
    }
    for (int i = 0; i < PANEL_COUNT; i++) g_panel_region[i] = regions[i];
    for (int i = 0; i < PANEL_REGION_COUNT; i++) g_region_active[i] = active[i];
}

static void host_rect(panel_region_t region, int window_w, int window_h, workspace_rect_t *out) {
    workspace_state_t *ws = &editor_workspace_state;
    int col_top = TOOLBAR_HEIGHT;
    int col_h = editor_workspace_column_height(window_h);
    int right_x = window_w - ws->right_width;
    workspace_rect_t r;
    switch (region) {
        case PANEL_REGION_LEFT_TOP:
            r = (workspace_rect_t){0, col_top, ws->left_width, ws->left_split_y};
            break;
        case PANEL_REGION_RIGHT_TOP:
            r = (workspace_rect_t){right_x, col_top, ws->right_width, ws->right_split_y};
            break;
        case PANEL_REGION_LEFT_BOTTOM:
            r = (workspace_rect_t){0, col_top + ws->left_split_y, ws->left_width, col_h - ws->left_split_y};
            break;
        default:
            r = (workspace_rect_t){right_x, col_top + ws->right_split_y, ws->right_width, col_h - ws->right_split_y};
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
        g_region_tab_items[region][count].label = g_panels[panel].label;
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

static int panel_body(const workspace_rect_t *host, int *x, int *y, int *w, int *h) {
    *y = host->y + TAB_BAR_HEIGHT;
    *h = host->h - TAB_BAR_HEIGHT - 1;
    *x = host->x + 1;
    *w = host->w - 2;
    return *h > 0 && *w > 0;
}

static int update_region(panel_region_t region, int window_w, int window_h) {
    workspace_rect_t host;
    host_rect(region, window_w, window_h, &host);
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
        editor_workspace_layout_save_panels();
    }
    int x, y, w, h;
    if (g_region_active[region] >= 0 && panel_body(&host, &x, &y, &w, &h)) g_panels[g_region_active[region]].update(x, y, w, h);
    return 0;
}

static void draw_region(panel_region_t region, int window_w, int window_h) {
    workspace_rect_t host;
    host_rect(region, window_w, window_h, &host);
    ui_layout_draw_panel(host.x, host.y, host.w, host.h, TAB_BAR_HEIGHT);
    build_region_tabs(region);
    ui_tabs_draw(&g_region_tabs[region], host.x, host.y, host.w);
    int x, y, w, h;
    if (g_region_active[region] >= 0 && panel_body(&host, &x, &y, &w, &h)) g_panels[g_region_active[region]].draw(x, y, w, h);
}

int editor_workspace_panels_update(int window_w, int window_h) {
    ensure_textures();
    for (int region = 0; region < PANEL_REGION_COUNT; region++)
        if (update_region((panel_region_t)region, window_w, window_h)) return 1;
    return 0;
}

void editor_workspace_panels_draw(int window_w, int window_h) {
    ensure_textures();
    for (int region = 0; region < PANEL_REGION_COUNT; region++) draw_region((panel_region_t)region, window_w, window_h);
}

static void move_panel_to(editor_panel_t panel, panel_region_t target) {
    panel_region_t old = g_panel_region[panel];
    if (old == target) return;
    g_panel_region[panel] = target;
    g_region_active[target] = panel;
    if (g_region_active[old] == (int)panel) g_region_active[old] = first_panel_in_region(old);
    editor_workspace_layout_save_panels();
}

static void move_choice_rect(panel_region_t region, int dx, int dy, workspace_rect_t *out) {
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
        move_choice_rect((panel_region_t)region, dx, dy, &choice);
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
    ensure_textures();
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
