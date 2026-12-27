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

#include "editor/dialogs/close_scene.h"
#include "platform/common/window.h"
#include "editor/ui/font.h"
#include "editor/ui/kit.h"
#include "editor/ui/theme.h"
#include "editor/ui/common.h"
#include "editor/ui/dialog.h"
#include "editor/ui/windows.h"

#define DEFAULT_W      360
#define DEFAULT_H      156
#define DIALOG_WIDTH   g_dw
#define DIALOG_HEIGHT  g_dh
static int g_dw = DEFAULT_W, g_dh = DEFAULT_H;
static ui_dialog_drag_t g_drag;
static ui_window_t g_win = UI_WINDOW_INIT(close_scene_dialog_is_open, close_scene_dialog_update, close_scene_dialog_draw);
#define BUTTON_GAP       10
#define BUTTON_ROW_H     40
#define TITLEBAR_HEIGHT   40
#define CLOSE_BTN_SIZE    22

static int g_is_open = 0;
static int g_tab_index = -1;
static close_scene_target_t g_target = CLOSE_SCENE_TARGET_SCENE;
static close_scene_result_t g_pending_result = CLOSE_SCENE_RESULT_NONE;

static window_texture_t *g_title_tex = NULL;
static int g_title_w = 0, g_title_h = 0;


static int g_ready = 0;

static unsigned g_theme_seen;

static void ensure_ready(void) {
    if (ui_dialog_is_current(&g_ready, &g_theme_seen, close_scene_dialog_shutdown)) return;

    g_title_tex = ui_make_text_texture("Unsaved changes", FONT_WEIGHT_BOLD, 16, &g_title_w, &g_title_h);
}

void close_scene_dialog_open(close_scene_target_t target, int tab_index) {
    ensure_ready();
    g_target = target;
    g_tab_index = tab_index;
    g_pending_result = CLOSE_SCENE_RESULT_NONE;
    g_is_open = 1;
    ui_dialog_drag_reset(&g_drag);
    ui_windows_show(&g_win);
}

int close_scene_dialog_is_open(void) { return g_is_open; }
int close_scene_dialog_get_tab_index(void) { return g_tab_index; }

static void compute_button_positions(int dx, int dy, int *cancel_x, int *dont_save_x, int *save_x, int *buttons_y) {
    *buttons_y = dy + DIALOG_HEIGHT - 16 - BUTTON_ROW_H;
    *cancel_x = dx + DIALOG_WIDTH - 16 - ui_kit_button_width("Cancel");
    *dont_save_x = *cancel_x - BUTTON_GAP - ui_kit_button_width("Don't Save");
    *save_x = *dont_save_x - BUTTON_GAP - ui_kit_button_width("Save");
}

void close_scene_dialog_update(int window_w, int window_h) {
    if (!g_is_open) return;

    int dx, dy;
    ui_dialog_place(&g_drag, 1, window_w, window_h, DEFAULT_W, DEFAULT_H, DEFAULT_W, DEFAULT_H, TITLEBAR_HEIGHT, 1, &dx, &dy, &g_dw, &g_dh);

    int cancel_x, dont_save_x, save_x, buttons_y;
    compute_button_positions(dx, dy, &cancel_x, &dont_save_x, &save_x, &buttons_y);

    int mx = window_mouse_x(), my = window_mouse_y();
    int close_x = dx + DIALOG_WIDTH - 16 - CLOSE_BTN_SIZE;
    int close_y = dy + (TITLEBAR_HEIGHT - CLOSE_BTN_SIZE) / 2;
    if (window_mouse_left_just_pressed() && ui_dialog_close_button_hit(mx, my, close_x, close_y, CLOSE_BTN_SIZE)) {
        g_pending_result = CLOSE_SCENE_RESULT_CANCEL;
        g_is_open = 0;
        return;
    }
    if (!window_mouse_left_just_pressed()) return;

    if (mx >= save_x && mx < save_x + ui_kit_button_width("Save") && my >= buttons_y && my < buttons_y + UI_KIT_BUTTON_H) {
        g_pending_result = CLOSE_SCENE_RESULT_SAVE;
        g_is_open = 0;
    } else if (mx >= dont_save_x && mx < dont_save_x + ui_kit_button_width("Don't Save") && my >= buttons_y && my < buttons_y + UI_KIT_BUTTON_H) {
        g_pending_result = CLOSE_SCENE_RESULT_DONT_SAVE;
        g_is_open = 0;
    } else if (mx >= cancel_x && mx < cancel_x + ui_kit_button_width("Cancel") && my >= buttons_y && my < buttons_y + UI_KIT_BUTTON_H) {
        g_pending_result = CLOSE_SCENE_RESULT_CANCEL;
        g_is_open = 0;
    }
}

void close_scene_dialog_draw(int window_w, int window_h) {
    if (!g_is_open) return;

    ui_dialog_draw_backdrop(window_w, window_h);

    int dx, dy;
    ui_dialog_place(&g_drag, 0, window_w, window_h, DEFAULT_W, DEFAULT_H, DEFAULT_W, DEFAULT_H, TITLEBAR_HEIGHT, 1, &dx, &dy, &g_dw, &g_dh);

    ui_dialog_draw_frame(dx, dy, DIALOG_WIDTH, DIALOG_HEIGHT);
    ui_dialog_draw_title_left(g_title_tex, g_title_w, g_title_h, dx, dy, TITLEBAR_HEIGHT, 16);
    ui_dialog_draw_close_button(dx + DIALOG_WIDTH - 16 - CLOSE_BTN_SIZE,
                                dy + (TITLEBAR_HEIGHT - CLOSE_BTN_SIZE) / 2, CLOSE_BTN_SIZE);

    int cancel_x, dont_save_x, save_x, buttons_y;
    compute_button_positions(dx, dy, &cancel_x, &dont_save_x, &save_x, &buttons_y);

    ui_kit_button("Save", save_x, buttons_y, ui_kit_button_width("Save"), UI_KIT_BUTTON_H, 1, 1);
    ui_kit_button("Don't Save", dont_save_x, buttons_y, ui_kit_button_width("Don't Save"), UI_KIT_BUTTON_H, 1, 0);
    ui_kit_button("Cancel", cancel_x, buttons_y, ui_kit_button_width("Cancel"), UI_KIT_BUTTON_H, 1, 0);
}

close_scene_result_t close_scene_dialog_consume_result(close_scene_target_t target) {
    if (target != g_target) return CLOSE_SCENE_RESULT_NONE;
    close_scene_result_t r = g_pending_result;
    g_pending_result = CLOSE_SCENE_RESULT_NONE;
    return r;
}

void close_scene_dialog_shutdown(void) {
    if (g_title_tex) window_destroy_texture(g_title_tex);
    g_title_tex = NULL;
    g_ready = 0;
    g_is_open = 0;
}
