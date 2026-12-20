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

#ifndef UI_RUN_WINDOW_H
#define UI_RUN_WINDOW_H

#include "editor/ui/dialog.h"

#define RUN_WINDOW_TITLEBAR_HEIGHT 40
#define RUN_WINDOW_TOOLBAR_HEIGHT 44
#define RUN_WINDOW_BUTTON_HEIGHT 30
#define RUN_WINDOW_CLOSE_SIZE 22
#define RUN_WINDOW_MARGIN 8
#define RUN_WINDOW_MAX_BUTTONS 8

typedef struct {
    const char *label;
    int enabled;
    int primary;
} run_window_button_t;

void run_window_place(ui_dialog_drag_t *drag, int interactive, int window_w, int window_h,
                      int content_w, int content_h, int *x, int *y, int *w, int *h);
void run_window_layout_view(int x, int y, int w, int h, int content_w, int content_h, int integer_scale,
                            int *view_x, int *view_y, int *view_w, int *view_h);
int run_window_close_hit(int x, int y, int w);
int run_window_button_clicked(const run_window_button_t *buttons, int count, int x, int y);
void run_window_draw_frame(int window_w, int window_h, int x, int y, int w, int h, const char *title);
void run_window_draw_buttons(const run_window_button_t *buttons, int count, int x, int y);

#endif
