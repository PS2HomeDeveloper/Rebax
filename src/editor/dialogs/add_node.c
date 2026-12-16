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

#include <string.h>
#include <stddef.h>

#include "editor/dialogs/add_node.h"
#include "scene/scene_data.h"
#include "platform/common/window.h"
#include "editor/ui/labeled_button.h"
#include "editor/ui/shape_provider.h"
#include "editor/ui/icon_atlas.h"
#include "dev_systems/nodes/runtime/node_registry.h"
#include "editor/ui/text_field.h"
#include "editor/ui/font.h"
#include "editor/ui/theme.h"
#include "editor/ui/base.h"
#include "editor/ui/selection.h"
#include "editor/ui/dialog.h"
#include "editor/ui/windows.h"
#include "editor/ui/scrollbar.h"

#define DEFAULT_W        320
#define DEFAULT_H        320
#define DIALOG_WIDTH     g_dw
#define DIALOG_HEIGHT    g_dh
static int g_dw = DEFAULT_W, g_dh = DEFAULT_H;
#define DIALOG_PADDING    16
static ui_dialog_drag_t g_drag;
static ui_window_t g_win = UI_WINDOW_INIT(add_node_dialog_is_open, add_node_dialog_update, add_node_dialog_draw);
#define TITLE_HEIGHT       32
#define CLOSE_BTN_SIZE     22
#define SEARCH_HEIGHT      26
#define SEARCH_ICON_GAP     6
#define GAP                8
#define ROW_HEIGHT         28
#define ICON_SIZE          16
#define MAX_NODE_TYPES     128

static int g_is_open = 0;
static int g_hovered_index = -1;
static unsigned g_last_act_tick;
static int g_selected_index = 0;
static int g_scroll = 0;
static int g_scroll_dragging = 0;
static int g_press_index = -1;
static int g_press_moved = 0;

static text_field_t g_search_field;

static labeled_button_t  g_cancel_btn, g_add_btn;
static window_texture_t *g_cancel_btn_tex, *g_cancel_txt_tex;
static window_texture_t *g_add_btn_tex, *g_add_txt_tex;
static window_texture_t *g_title_tex = NULL;
static int g_title_w = 0, g_title_h = 0;
static window_texture_t *g_hover_tex = NULL;
static window_texture_t *g_selected_tex = NULL;

static window_texture_t *g_name_tex[MAX_NODE_TYPES];
static int g_name_w[MAX_NODE_TYPES], g_name_h[MAX_NODE_TYPES];

static int g_ready = 0;

static unsigned g_theme_seen;

static void ensure_ready(void) {
    if (g_ready && g_theme_seen != ui_theme_revision()) add_node_dialog_shutdown();
    if (g_ready) return;
    g_theme_seen = ui_theme_revision();
    g_ready = 1;

    text_field_init(&g_search_field);

    g_title_tex = ui_make_text_texture("Add Node", FONT_WEIGHT_BOLD, 17, &g_title_w, &g_title_h);

    g_cancel_btn = labeled_button_create("Cancel", FONT_WEIGHT_REGULAR, 15, 14, 6, 3,
                                          UI_COLOR_BUTTON_BLUE.r, UI_COLOR_BUTTON_BLUE.g, UI_COLOR_BUTTON_BLUE.b);
    g_cancel_btn_tex = window_create_texture(g_cancel_btn.shape_img.pixels, g_cancel_btn.shape_img.px_w, g_cancel_btn.shape_img.px_h);
    g_cancel_txt_tex = window_create_texture(g_cancel_btn.text_img.pixels, g_cancel_btn.text_img.px_w, g_cancel_btn.text_img.px_h);

    g_add_btn = labeled_button_create("Add", FONT_WEIGHT_REGULAR, 15, 14, 6, 3,
                                       UI_COLOR_BUTTON_BLUE.r, UI_COLOR_BUTTON_BLUE.g, UI_COLOR_BUTTON_BLUE.b);
    g_add_btn_tex = window_create_texture(g_add_btn.shape_img.pixels, g_add_btn.shape_img.px_w, g_add_btn.shape_img.px_h);
    g_add_txt_tex = window_create_texture(g_add_btn.text_img.pixels, g_add_btn.text_img.px_w, g_add_btn.text_img.px_h);

    icon_atlas_init();

    int count = node_registry_count();
    for (int i = 0; i < count && i < MAX_NODE_TYPES; i++) {
        const node_registry_entry_t *entry = node_registry_get_by_index(i);
        font_text_image_t txt = font_render_text(entry->name, FONT_WEIGHT_REGULAR, 15);
        g_name_tex[i] = (txt.pixels != NULL) ? window_create_texture(txt.pixels, txt.px_w, txt.px_h) : NULL;
        g_name_w[i] = txt.width;
        g_name_h[i] = txt.height;
        font_free_text_image(&txt);
    }

    int list_w = DIALOG_WIDTH - DIALOG_PADDING * 2;
    g_hover_tex = ui_selection_make_hover(list_w, ROW_HEIGHT, 8);
    g_selected_tex = ui_selection_make_selected(list_w, ROW_HEIGHT, 8);
}

void add_node_dialog_open(void) {
    ensure_ready();
    g_is_open = 1;
    ui_windows_show(&g_win);
    ui_dialog_drag_reset(&g_drag);
    g_selected_index = 0;
    g_scroll = 0;
    g_press_index = -1;
    g_search_field.text[0] = '\0';
    g_search_field.cursor_pos = 0;
    g_search_field.scroll_offset = 0;
}

int add_node_dialog_is_open(void) { return g_is_open; }

void add_node_dialog_update(int window_w, int window_h) {
    if (!g_is_open) return;

    int dx, dy;
    ui_dialog_place(&g_drag, 1, window_w, window_h, DEFAULT_W, DEFAULT_H, DEFAULT_W, DEFAULT_H, TITLE_HEIGHT, 1, &dx, &dy, &g_dw, &g_dh);
    int close_x = dx + DIALOG_WIDTH - DIALOG_PADDING - CLOSE_BTN_SIZE;
    int close_y = dy + (TITLE_HEIGHT - CLOSE_BTN_SIZE) / 2;
    if (window_mouse_left_just_pressed() &&
        ui_dialog_close_button_hit(window_mouse_x(), window_mouse_y(), close_x, close_y, CLOSE_BTN_SIZE)) {
        g_is_open = 0;
        window_stop_text_input();
        return;
    }

    int search_y = dy + DIALOG_PADDING + TITLE_HEIGHT;
    int list_x   = dx + DIALOG_PADDING;
    int list_y   = search_y + SEARCH_HEIGHT + GAP;
    int list_w   = DIALOG_WIDTH - DIALOG_PADDING * 2;

    int search_field_x = list_x + ICON_SIZE + SEARCH_ICON_GAP;
    int search_field_w = list_w - ICON_SIZE - SEARCH_ICON_GAP;
    text_field_update(&g_search_field, search_field_x, search_y, search_field_w, SEARCH_HEIGHT, search_field_w);

    int mx = window_mouse_x(), my = window_mouse_y();
    int count = node_registry_count();
    int list_h = dy + DIALOG_HEIGHT - DIALOG_PADDING - g_cancel_btn.height - GAP - list_y;
    int shown = 0;
    for (int i = 0; i < count; i++) {
        const node_registry_entry_t *entry = node_registry_get_by_index(i);
        if (ui_text_contains_ci(entry->name, g_search_field.text)) shown++;
    }
    ui_scrollbar_update(&g_scroll, &g_scroll_dragging, list_x, list_w, list_y, list_h,
                        shown * ROW_HEIGHT, ROW_HEIGHT);

    int touch = window_pointer_is_touch();
    int pressed = window_mouse_left_just_pressed() && !g_scroll_dragging;
    int activate = -1;
    g_hovered_index = -1;
    int visible_row = 0;
    for (int i = 0; i < count; i++) {
        const node_registry_entry_t *entry = node_registry_get_by_index(i);
        if (!ui_text_contains_ci(entry->name, g_search_field.text)) continue;
        int row_y = list_y + visible_row * ROW_HEIGHT - g_scroll;
        visible_row++;
        if (my < list_y || my >= list_y + list_h) continue;
        if (mx >= list_x && mx < list_x + list_w - UI_SCROLLBAR_WIDTH && my >= row_y && my < row_y + ROW_HEIGHT) {
            if (!touch) g_hovered_index = i;
            if (pressed) {
                if (touch) {
                    g_press_index = i;
                    g_press_moved = 0;
                } else {
                    activate = i;
                }
            }
        }
    }
    if (touch) {
        if (g_scroll_dragging == 2) g_press_moved = 1;
        if (g_press_index >= 0 && !window_mouse_left_down()) {
            if (!g_press_moved) activate = g_press_index;
            g_press_index = -1;
        }
    }
    if (activate >= 0) {
        unsigned now = window_ticks();
        int dbl = (g_selected_index == activate && g_last_act_tick != 0 && now - g_last_act_tick < 450);
        g_selected_index = activate;
        g_last_act_tick = dbl ? 0 : now;
        if (dbl) {
            const node_registry_entry_t *entry = node_registry_get_by_index(g_selected_index);
            if (entry != NULL) scene_data_add_node(entry->type, entry->name);
            g_is_open = 0;
            window_stop_text_input();
            return;
        }
    }

    int buttons_y = dy + DIALOG_HEIGHT - DIALOG_PADDING - g_cancel_btn.height;
    int add_x    = dx + DIALOG_WIDTH - DIALOG_PADDING - g_add_btn.width;
    int cancel_x = add_x - 8 - g_cancel_btn.width;

    if (window_mouse_left_just_pressed()) {
        int inside_dialog = (mx >= dx && mx < dx + DIALOG_WIDTH && my >= dy && my < dy + DIALOG_HEIGHT);
        if (mx >= cancel_x && mx < cancel_x + g_cancel_btn.width
            && my >= buttons_y && my < buttons_y + g_cancel_btn.height) {
            g_is_open = 0;
            window_stop_text_input();
        } else if (mx >= add_x && mx < add_x + g_add_btn.width
                   && my >= buttons_y && my < buttons_y + g_add_btn.height) {
            const node_registry_entry_t *entry = node_registry_get_by_index(g_selected_index);
            if (entry != NULL) {
                scene_data_add_node(entry->type, entry->name);
            }
            g_is_open = 0;
            window_stop_text_input();
        } else if (!inside_dialog && !g_search_field.focused) {
        }
    }

    if (!g_search_field.focused) {
        window_stop_text_input();
    } else {
        window_start_text_input();
    }
}

void add_node_dialog_draw(int window_w, int window_h) {
    if (!g_is_open) return;

    ui_dialog_draw_backdrop(window_w, window_h);
    int dx, dy;
    ui_dialog_place(&g_drag, 0, window_w, window_h, DEFAULT_W, DEFAULT_H, DEFAULT_W, DEFAULT_H, TITLE_HEIGHT, 1, &dx, &dy, &g_dw, &g_dh);

    ui_dialog_draw_frame(dx, dy, DIALOG_WIDTH, DIALOG_HEIGHT);
    ui_dialog_draw_title_left(g_title_tex, g_title_w, g_title_h, dx, dy, TITLE_HEIGHT, DIALOG_PADDING);
    ui_dialog_draw_close_button(dx + DIALOG_WIDTH - DIALOG_PADDING - CLOSE_BTN_SIZE,
                                dy + (TITLE_HEIGHT - CLOSE_BTN_SIZE) / 2, CLOSE_BTN_SIZE);

    int search_y = dy + DIALOG_PADDING + TITLE_HEIGHT;
    int list_x   = dx + DIALOG_PADDING;
    int list_y   = search_y + SEARCH_HEIGHT + GAP;
    int list_w   = DIALOG_WIDTH - DIALOG_PADDING * 2;

    int search_field_x = list_x + ICON_SIZE + SEARCH_ICON_GAP;
    int search_field_w = list_w - ICON_SIZE - SEARCH_ICON_GAP;
    icon_atlas_draw(ICON_search, list_x, search_y + (SEARCH_HEIGHT - ICON_SIZE) / 2, ICON_SIZE);
    text_field_draw(&g_search_field, search_field_x, search_y, search_field_w, SEARCH_HEIGHT, 13);

    int count = node_registry_count();
    int list_h = dy + DIALOG_HEIGHT - DIALOG_PADDING - g_cancel_btn.height - GAP - list_y;
    int visible_row = 0;
    window_set_clip_rect(list_x, list_y, list_w, list_h);
    for (int i = 0; i < count; i++) {
        const node_registry_entry_t *entry = node_registry_get_by_index(i);
        if (!ui_text_contains_ci(entry->name, g_search_field.text)) continue;
        int row_y = list_y + visible_row * ROW_HEIGHT - g_scroll;
        if (row_y + ROW_HEIGHT < list_y || row_y > list_y + list_h) {
            visible_row++;
            continue;
        }

        if (i == g_selected_index && g_selected_tex != NULL) {
            window_draw_texture(g_selected_tex, list_x, row_y, list_w, ROW_HEIGHT);
        } else if (i == g_hovered_index && g_hover_tex != NULL) {
            window_draw_texture(g_hover_tex, list_x, row_y, list_w, ROW_HEIGHT);
        }

        int icon_x = list_x + 6;
        int icon_y = row_y + (ROW_HEIGHT - ICON_SIZE) / 2;
        icon_atlas_draw(entry->icon_id, icon_x, icon_y, ICON_SIZE);

        if (g_name_tex[i] != NULL) {
            int name_x = icon_x + ICON_SIZE + 6;
            window_draw_texture(g_name_tex[i], name_x, row_y + (ROW_HEIGHT - g_name_h[i]) / 2,
                                 g_name_w[i], g_name_h[i]);
        }

        visible_row++;
    }
    window_clear_clip_rect();
    ui_scrollbar_draw(g_scroll, list_x, list_w, list_y, list_h, visible_row * ROW_HEIGHT);

    int buttons_y = dy + DIALOG_HEIGHT - DIALOG_PADDING - g_cancel_btn.height;
    int add_x    = dx + DIALOG_WIDTH - DIALOG_PADDING - g_add_btn.width;
    int cancel_x = add_x - 8 - g_cancel_btn.width;

    window_draw_texture(g_cancel_btn_tex, cancel_x, buttons_y, g_cancel_btn.width, g_cancel_btn.height);
    window_draw_texture(g_cancel_txt_tex, cancel_x + g_cancel_btn.text_offset_x, buttons_y + g_cancel_btn.text_offset_y,
                         g_cancel_btn.text_img.width, g_cancel_btn.text_img.height);

    window_draw_texture(g_add_btn_tex, add_x, buttons_y, g_add_btn.width, g_add_btn.height);
    window_draw_texture(g_add_txt_tex, add_x + g_add_btn.text_offset_x, buttons_y + g_add_btn.text_offset_y,
                         g_add_btn.text_img.width, g_add_btn.text_img.height);
}

void add_node_dialog_shutdown(void) {
    if (g_title_tex) window_destroy_texture(g_title_tex);
    if (g_cancel_btn_tex) window_destroy_texture(g_cancel_btn_tex);
    if (g_cancel_txt_tex) window_destroy_texture(g_cancel_txt_tex);
    if (g_add_btn_tex) window_destroy_texture(g_add_btn_tex);
    if (g_add_txt_tex) window_destroy_texture(g_add_txt_tex);
    if (g_hover_tex) window_destroy_texture(g_hover_tex);
    if (g_selected_tex) window_destroy_texture(g_selected_tex);
    for (int i = 0; i < MAX_NODE_TYPES; i++) {
        if (g_name_tex[i]) window_destroy_texture(g_name_tex[i]);
    }
    text_field_free(&g_search_field);
    labeled_button_free(&g_cancel_btn);
    labeled_button_free(&g_add_btn);
    g_is_open = 0;
    g_ready = 0;
}
