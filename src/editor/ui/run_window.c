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

#include "core/engine_settings.h"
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
static int g_bar_on, g_bar_track, g_bar_start_x;
static float g_bar_time;

static int takeover(void) {
#if defined(__ANDROID__)
    return !engine_settings_run_inside_editor();
#else
    return 0;
#endif
}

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

static int toolbar_min_width(void) {
    run_window_button_t buttons[RUN_WINDOW_MAX_BUTTONS];
    int count = toolbar_fill(buttons);
    int total = RUN_WINDOW_MARGIN * 2;
    for (int i = 0; i < count; i++) total += button_width(buttons[i].label) + (i > 0 ? 6 : 0);
    return total < 260 ? 260 : total;
}

static void place(int interactive, int window_w, int window_h, int *x, int *y, int *w, int *h) {
    int content_w = 1280, content_h = 720;
    int def_w, def_h;
    if (g_source->content_size != NULL) g_source->content_size(&content_w, &content_h);
    def_w = content_w + RUN_WINDOW_MARGIN * 2;
    def_h = content_h + RUN_WINDOW_TITLEBAR_HEIGHT + RUN_WINDOW_TOOLBAR_HEIGHT + RUN_WINDOW_MARGIN;
    int min_w = toolbar_min_width();
    if (def_w < 520) def_w = 520;
    if (def_w < min_w) def_w = min_w;
    if (def_h < 320) def_h = 320;
    if (g_drag.placed && g_drag.w < min_w) g_drag.w = min_w;
    ui_dialog_place(&g_drag, interactive, window_w, window_h, def_w, def_h, min_w, 260,
                    RUN_WINDOW_TITLEBAR_HEIGHT, 1, x, y, w, h);
}

static void layout(int x, int y, int w, int h, int full, run_window_view_t *view) {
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
    if (full) {
        view->panel_x = x;
        view->panel_y = y;
        view->panel_w = w;
        view->panel_h = h;
    } else {
        view->panel_x = x + RUN_WINDOW_MARGIN;
        view->panel_y = y + RUN_WINDOW_TITLEBAR_HEIGHT + RUN_WINDOW_TOOLBAR_HEIGHT;
        view->panel_w = w - RUN_WINDOW_MARGIN * 2;
        view->panel_h = h - RUN_WINDOW_TITLEBAR_HEIGHT - RUN_WINDOW_TOOLBAR_HEIGHT - RUN_WINDOW_MARGIN;
    }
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

static void bar_geometry(int window_w, int window_h, int *bar, int *bx, int *by, int *size) {
    int base = window_w < window_h ? window_w : window_h;
    *bar = base * 28 / 100;
    *size = *bar * 70 / 100;
    *bx = window_w - *bar + (*bar - *size) / 2;
    *by = window_h / 2 - *size / 2;
}

static void bar_line(int x1, int y1, int x2, int y2, int t) {
    int dx = x2 - x1, dy = y2 - y1;
    int steps = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy);
    if (steps < 1) steps = 1;
    for (int i = 0; i <= steps; i++) {
        window_fill_rect(x1 + dx * i / steps - t / 2, y1 + dy * i / steps - t / 2, t, t, 255, 255, 255);
    }
}

static void takeover_update(int window_w, int window_h) {
    int mx = window_mouse_x(), my = window_mouse_y();
    if (g_bar_on) {
        int bar, bx, by, size, pad;
        g_bar_time -= window_get_delta_time();
        if (g_bar_time <= 0.0f) g_bar_on = 0;
        if (window_mouse_left_just_pressed()) {
            bar_geometry(window_w, window_h, &bar, &bx, &by, &size);
            pad = size / 5;
            if (mx >= bx - pad && mx < bx + size + pad && my >= by - pad && my < by + size + pad) {
                g_bar_on = 0;
                if (g_source->closed != NULL) g_source->closed();
            } else {
                g_bar_time = 4.0f;
            }
        }
        return;
    }
    if (window_mouse_left_just_pressed() && mx > window_w * 88 / 100) {
        g_bar_track = 1;
        g_bar_start_x = mx;
    }
    if (g_bar_track && window_mouse_left_down() && g_bar_start_x - mx > window_w * 4 / 100) {
        g_bar_on = 1;
        g_bar_time = 4.0f;
        g_bar_track = 0;
    }
    if (!window_mouse_left_down()) g_bar_track = 0;
}

static void takeover_draw_bar(int window_w, int window_h) {
    int bar, bx, by, size, cx, cy, len, thick;
    bar_geometry(window_w, window_h, &bar, &bx, &by, &size);
    if (!g_bar_on) {
        int tab = bar / 8 < 6 ? 6 : bar / 8;
        window_fill_rect_alpha(window_w - tab, by, tab, size, 255, 255, 255, 70);
        return;
    }
    window_fill_rect_alpha(window_w - bar, 0, bar, window_h, 18, 20, 28, 235);
    window_fill_rect(window_w - bar, 0, 1, window_h, 90, 100, 125);
    window_fill_rect(bx, by, size, size, 46, 112, 222);
    cx = bx + size / 2;
    cy = by + size / 2;
    len = size * 28 / 100;
    thick = size / 14 < 3 ? 3 : size / 14;
    bar_line(cx - len, cy, cx + len, cy, thick);
    bar_line(cx - len, cy, cx - len / 4, cy - len * 3 / 4, thick);
    bar_line(cx - len, cy, cx - len / 4, cy + len * 3 / 4, thick);
}

static void window_update(int window_w, int window_h) {
    run_window_button_t buttons[RUN_WINDOW_MAX_BUTTONS];
    run_window_view_t view;
    int x, y, w, h, count, clicked;
    if (!g_open || g_source == NULL) return;
    if (takeover()) {
        takeover_update(window_w, window_h);
        if (!g_open || g_source == NULL) return;
        layout(0, 0, window_w, window_h, 1, &view);
        if (g_source->frame_update != NULL) g_source->frame_update(&view);
        return;
    }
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
    layout(x, y, w, h, 0, &view);
    if (g_source->frame_update != NULL) g_source->frame_update(&view);
}

static void draw_overlay(const run_window_view_t *view) {
    char fps[48];
    const char *label = g_source->overlay_label != NULL ? g_source->overlay_label() : NULL;
    int fps_value = g_source->overlay_fps != NULL ? (int)(g_source->overlay_fps() + 0.5f) : -1;
    int box_w = 0, lines = 0, ty = view->panel_y + 12;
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
    window_fill_rect(view->panel_x + 8, view->panel_y + 8, box_w + 20, lines * 16 + 8, 0, 0, 0);
    if (label != NULL && label[0] != '\0') {
        ui_kit_text(label, 11, view->panel_x + 18, ty, 240, 240, 240);
        ty += 16;
    }
    if (fps_value >= 0) ui_kit_text(fps, 11, view->panel_x + 18, ty, 220, 220, 220);
}

static void window_draw(int window_w, int window_h) {
    run_window_button_t buttons[RUN_WINDOW_MAX_BUTTONS];
    run_window_view_t view;
    const char *title = game_title();
    int x, y, w, h, count, cursor, by;
    (void)window_w;
    (void)window_h;
    if (!g_open || g_source == NULL) return;
    if (takeover()) {
        layout(0, 0, window_w, window_h, 1, &view);
        window_fill_rect(0, 0, window_w, window_h, 0, 0, 0);
        window_set_clip_rect(0, 0, window_w, window_h);
        if (g_source->draw_content != NULL) g_source->draw_content(&view);
        draw_overlay(&view);
        if (g_source->draw_extra != NULL) g_source->draw_extra(&view);
        window_clear_clip_rect();
        takeover_draw_bar(window_w, window_h);
        return;
    }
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
    layout(x, y, w, h, 0, &view);
    window_fill_rect(view.x + 1, view.panel_y - 1, view.w - 2, 1, 58, 62, 72);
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
    g_bar_on = 0;
    g_bar_track = 0;
    if (g_open) ui_windows_show(&g_window);
}

void run_window_close(void) {
    g_open = 0;
    g_source = NULL;
}

int run_window_is_open(void) { return g_open; }
