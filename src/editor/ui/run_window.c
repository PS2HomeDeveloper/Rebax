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

#include "editor/ui/run_window.h"

#include <stdio.h>
#include <string.h>

#include "core/i18n.h"
#include "editor/ui/dialog.h"
#include "editor/ui/draw_kit.h"
#include "editor/ui/windows.h"
#include "platform/common/window.h"
#include "project/current_project.h"

static const run_window_source_t *g_source;
static int g_open;
static int g_overlay = 1;
static ui_dialog_drag_t g_drag;

static int window_is_open(void) { return g_open; }
static void window_update(int window_w, int window_h);
static void window_draw(int window_w, int window_h);

static ui_window_t g_window = UI_WINDOW_INIT(window_is_open, window_update, window_draw);

static int button_width(const char *label) {
    return ui_kit_text_width(label, 14) + 28;
}

static const char *game_title(void) {
    const project_settings_t *settings = current_project_get_settings();
    if (settings == NULL) return tr("Game");
    return settings->game_name[0] ? settings->game_name : settings->name;
}

static int toolbar_fill(run_window_button_t *buttons) {
    int count = g_source->toolbar != NULL ? g_source->toolbar(buttons) : 0;
    if (count > RUN_WINDOW_MAX_BUTTONS - 1) count = RUN_WINDOW_MAX_BUTTONS - 1;
    buttons[count].label = g_overlay ? tr("Hide overlay") : tr("Show overlay");
    buttons[count].enabled = 1;
    return count + 1;
}

static void place(int interactive, int window_w, int window_h, int *x, int *y, int *w, int *h) {
    int content_w = 1280, content_h = 720;
    int def_w, def_h;
    if (g_source->content_size != NULL) g_source->content_size(&content_w, &content_h);
    def_w = content_w + RUN_WINDOW_MARGIN * 2;
    def_h = content_h + RUN_WINDOW_TITLEBAR_HEIGHT + RUN_WINDOW_TOOLBAR_HEIGHT + RUN_WINDOW_MARGIN;
    if (def_w < 520) def_w = 520;
    if (def_h < 320) def_h = 320;
    ui_dialog_place(&g_drag, interactive, window_w, window_h, def_w, def_h, 420, 260,
                    RUN_WINDOW_TITLEBAR_HEIGHT, 1, x, y, w, h);
}

static void layout(int x, int y, int w, int h, run_window_view_t *view) {
    int content_w = 1280, content_h = 720;
    int integer_scale = g_source->integer_scale != NULL ? g_source->integer_scale() : 0;
    float scale_x, scale_y, scale;
    if (g_source->content_size != NULL) g_source->content_size(&content_w, &content_h);
    if (content_w < 1) content_w = 1;
    if (content_h < 1) content_h = 1;
    view->x = x;
    view->y = y;
    view->w = w;
    view->h = h;
    view->panel_x = x + RUN_WINDOW_MARGIN;
    view->panel_y = y + RUN_WINDOW_TITLEBAR_HEIGHT + RUN_WINDOW_TOOLBAR_HEIGHT;
    view->panel_w = w - RUN_WINDOW_MARGIN * 2;
    view->panel_h = h - RUN_WINDOW_TITLEBAR_HEIGHT - RUN_WINDOW_TOOLBAR_HEIGHT - RUN_WINDOW_MARGIN;
    if (view->panel_w < 1) view->panel_w = 1;
    if (view->panel_h < 1) view->panel_h = 1;
    scale_x = (float)view->panel_w / (float)content_w;
    scale_y = (float)view->panel_h / (float)content_h;
    scale = scale_x < scale_y ? scale_x : scale_y;
    if (integer_scale && scale >= 1.0f) scale = (float)((int)scale);
    if (scale <= 0.0f) scale = 0.01f;
    view->view_w = (int)((float)content_w * scale);
    view->view_h = (int)((float)content_h * scale);
    if (view->view_w < 1) view->view_w = 1;
    if (view->view_h < 1) view->view_h = 1;
    view->view_x = view->panel_x + (view->panel_w - view->view_w) / 2;
    view->view_y = view->panel_y + (view->panel_h - view->view_h) / 2;
    view->inside = window_mouse_x() >= view->view_x && window_mouse_x() < view->view_x + view->view_w &&
                   window_mouse_y() >= view->view_y && window_mouse_y() < view->view_y + view->view_h;
}

static int clicked_button(const run_window_button_t *buttons, int count, int x, int y) {
    int cursor = x + RUN_WINDOW_MARGIN;
    int by = y + RUN_WINDOW_TITLEBAR_HEIGHT + (RUN_WINDOW_TOOLBAR_HEIGHT - RUN_WINDOW_BUTTON_HEIGHT) / 2;
    for (int i = 0; i < count; i++) {
        int bw = button_width(buttons[i].label);
        if (buttons[i].enabled && ui_kit_clicked(cursor, by, bw, RUN_WINDOW_BUTTON_HEIGHT)) return i;
        cursor += bw + 6;
    }
    return -1;
}

static void window_update(int window_w, int window_h) {
    run_window_button_t buttons[RUN_WINDOW_MAX_BUTTONS];
    run_window_view_t view;
    int x, y, w, h, count, clicked;
    if (!g_open || g_source == NULL) return;
    place(1, window_w, window_h, &x, &y, &w, &h);
    if (window_mouse_left_just_pressed() &&
        ui_dialog_close_button_hit(window_mouse_x(), window_mouse_y(), x + w - 16 - RUN_WINDOW_CLOSE_SIZE,
                                   y + (RUN_WINDOW_TITLEBAR_HEIGHT - RUN_WINDOW_CLOSE_SIZE) / 2,
                                   RUN_WINDOW_CLOSE_SIZE)) {
        if (g_source->closed != NULL) g_source->closed();
        return;
    }
    count = toolbar_fill(buttons);
    clicked = clicked_button(buttons, count, x, y);
    if (clicked == count - 1) {
        g_overlay = !g_overlay;
    } else if (clicked >= 0 && g_source->button_clicked != NULL) {
        g_source->button_clicked(clicked);
        if (!g_open || g_source == NULL) return;
    }
    layout(x, y, w, h, &view);
    if (g_source->frame_update != NULL) g_source->frame_update(&view);
}

static void draw_overlay(const run_window_view_t *view) {
    char fps[48];
    const char *label = g_source->overlay_label != NULL ? g_source->overlay_label() : NULL;
    int fps_value = g_source->overlay_fps != NULL ? (int)(g_source->overlay_fps() + 0.5f) : -1;
    int box_w = 0, lines = 0, ty = view->view_y + 12;
    if (!g_overlay) return;
    if (label != NULL && label[0] != '\0') {
        box_w = ui_kit_text_width(label, 11);
        lines++;
    }
    if (fps_value >= 0) {
        snprintf(fps, sizeof(fps), "%s: %d", tr("FPS"), fps_value);
        if (ui_kit_text_width(fps, 11) > box_w) box_w = ui_kit_text_width(fps, 11);
        lines++;
    }
    if (lines == 0) return;
    window_fill_rect(view->view_x + 8, view->view_y + 8, box_w + 20, lines * 16 + 8, 0, 0, 0);
    if (label != NULL && label[0] != '\0') {
        ui_kit_text(label, 11, view->view_x + 18, ty, 240, 240, 240);
        ty += 16;
    }
    if (fps_value >= 0) ui_kit_text(fps, 11, view->view_x + 18, ty, 220, 220, 220);
}

static void window_draw(int window_w, int window_h) {
    run_window_button_t buttons[RUN_WINDOW_MAX_BUTTONS];
    run_window_view_t view;
    const char *title = game_title();
    int x, y, w, h, count, cursor, by;
    (void)window_w;
    (void)window_h;
    if (!g_open || g_source == NULL) return;
    place(0, window_w, window_h, &x, &y, &w, &h);
    ui_dialog_draw_frame(x, y, w, h);
    ui_kit_text(title, 14, x + 16, y + (RUN_WINDOW_TITLEBAR_HEIGHT - ui_kit_text_height(title, 14)) / 2, 235, 235, 235);
    ui_dialog_draw_close_button(x + w - 16 - RUN_WINDOW_CLOSE_SIZE,
                                y + (RUN_WINDOW_TITLEBAR_HEIGHT - RUN_WINDOW_CLOSE_SIZE) / 2, RUN_WINDOW_CLOSE_SIZE);
    count = toolbar_fill(buttons);
    cursor = x + RUN_WINDOW_MARGIN;
    by = y + RUN_WINDOW_TITLEBAR_HEIGHT + (RUN_WINDOW_TOOLBAR_HEIGHT - RUN_WINDOW_BUTTON_HEIGHT) / 2;
    for (int i = 0; i < count; i++) {
        int bw = button_width(buttons[i].label);
        ui_kit_button(buttons[i].label, cursor, by, bw, RUN_WINDOW_BUTTON_HEIGHT, buttons[i].enabled, 0);
        cursor += bw + 6;
    }
    layout(x, y, w, h, &view);
    window_fill_rect(view.panel_x, view.panel_y, view.panel_w, view.panel_h, 0, 0, 0);
    window_set_clip_rect(view.panel_x, view.panel_y, view.panel_w, view.panel_h);
    if (g_source->draw_content != NULL) g_source->draw_content(&view);
    draw_overlay(&view);
    if (g_source->draw_extra != NULL) g_source->draw_extra(&view);
    window_clear_clip_rect();
}

void run_window_open(const run_window_source_t *source) {
    g_source = source;
    g_open = source != NULL;
    if (g_open) ui_windows_show(&g_window);
}

void run_window_close(void) {
    g_open = 0;
    g_source = NULL;
}

int run_window_is_open(void) { return g_open; }
