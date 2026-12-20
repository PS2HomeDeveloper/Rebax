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

#include "editor/ui/draw_kit.h"
#include "platform/common/window.h"

static int button_width(const char *label) {
    return ui_kit_text_width(label, 14) + 28;
}

void run_window_place(ui_dialog_drag_t *drag, int interactive, int window_w, int window_h,
                      int content_w, int content_h, int *x, int *y, int *w, int *h) {
    int def_w = content_w + RUN_WINDOW_MARGIN * 2;
    int def_h = content_h + RUN_WINDOW_TITLEBAR_HEIGHT + RUN_WINDOW_TOOLBAR_HEIGHT + RUN_WINDOW_MARGIN * 2;
    if (def_w < 520) def_w = 520;
    if (def_h < 320) def_h = 320;
    ui_dialog_place(drag, interactive, window_w, window_h, def_w, def_h,
                    420, 260, RUN_WINDOW_TITLEBAR_HEIGHT, 1, x, y, w, h);
}

void run_window_layout_view(int x, int y, int w, int h, int content_w, int content_h, int integer_scale,
                            int *view_x, int *view_y, int *view_w, int *view_h) {
    int available_w = w - RUN_WINDOW_MARGIN * 2;
    int available_h = h - RUN_WINDOW_TITLEBAR_HEIGHT - RUN_WINDOW_TOOLBAR_HEIGHT - RUN_WINDOW_MARGIN * 2;
    float scale_x, scale_y, scale;
    if (content_w < 1) content_w = 1;
    if (content_h < 1) content_h = 1;
    if (available_w < 1) available_w = 1;
    if (available_h < 1) available_h = 1;
    scale_x = (float)available_w / (float)content_w;
    scale_y = (float)available_h / (float)content_h;
    scale = scale_x < scale_y ? scale_x : scale_y;
    if (integer_scale && scale >= 1.0f) scale = (float)((int)scale);
    if (scale <= 0.0f) scale = 0.01f;
    *view_w = (int)((float)content_w * scale);
    *view_h = (int)((float)content_h * scale);
    if (*view_w < 1) *view_w = 1;
    if (*view_h < 1) *view_h = 1;
    *view_x = x + RUN_WINDOW_MARGIN + (available_w - *view_w) / 2;
    *view_y = y + RUN_WINDOW_TITLEBAR_HEIGHT + RUN_WINDOW_TOOLBAR_HEIGHT + RUN_WINDOW_MARGIN +
              (available_h - *view_h) / 2;
}

int run_window_close_hit(int x, int y, int w) {
    return window_mouse_left_just_pressed() &&
           ui_dialog_close_button_hit(window_mouse_x(), window_mouse_y(), x + w - 16 - RUN_WINDOW_CLOSE_SIZE,
                                      y + (RUN_WINDOW_TITLEBAR_HEIGHT - RUN_WINDOW_CLOSE_SIZE) / 2,
                                      RUN_WINDOW_CLOSE_SIZE);
}

int run_window_button_clicked(const run_window_button_t *buttons, int count, int x, int y) {
    int cursor = x + RUN_WINDOW_MARGIN;
    int by = y + RUN_WINDOW_TITLEBAR_HEIGHT + (RUN_WINDOW_TOOLBAR_HEIGHT - RUN_WINDOW_BUTTON_HEIGHT) / 2;
    for (int i = 0; i < count; i++) {
        int bw = button_width(buttons[i].label);
        if (buttons[i].enabled && ui_kit_clicked(cursor, by, bw, RUN_WINDOW_BUTTON_HEIGHT)) return i;
        cursor += bw + 6;
    }
    return -1;
}

void run_window_draw_frame(int window_w, int window_h, int x, int y, int w, int h, const char *title) {
    ui_dialog_draw_backdrop(window_w, window_h);
    ui_dialog_draw_frame(x, y, w, h);
    ui_kit_text(title, 14, x + 16, y + (RUN_WINDOW_TITLEBAR_HEIGHT - ui_kit_text_height(title, 14)) / 2,
                235, 235, 235);
    ui_dialog_draw_close_button(x + w - 16 - RUN_WINDOW_CLOSE_SIZE,
                                y + (RUN_WINDOW_TITLEBAR_HEIGHT - RUN_WINDOW_CLOSE_SIZE) / 2,
                                RUN_WINDOW_CLOSE_SIZE);
}

void run_window_draw_buttons(const run_window_button_t *buttons, int count, int x, int y) {
    int cursor = x + RUN_WINDOW_MARGIN;
    int by = y + RUN_WINDOW_TITLEBAR_HEIGHT + (RUN_WINDOW_TOOLBAR_HEIGHT - RUN_WINDOW_BUTTON_HEIGHT) / 2;
    for (int i = 0; i < count; i++) {
        int bw = button_width(buttons[i].label);
        ui_kit_button(buttons[i].label, cursor, by, bw, RUN_WINDOW_BUTTON_HEIGHT, buttons[i].enabled, buttons[i].primary);
        cursor += bw + 6;
    }
}
