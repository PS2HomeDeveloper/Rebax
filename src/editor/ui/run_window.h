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

#define RUN_WINDOW_TITLEBAR_HEIGHT 40
#define RUN_WINDOW_TOOLBAR_HEIGHT 44
#define RUN_WINDOW_BUTTON_HEIGHT 30
#define RUN_WINDOW_CLOSE_SIZE 22
#define RUN_WINDOW_MARGIN 8
#define RUN_WINDOW_MAX_BUTTONS 8

typedef struct {
    const char *label;
    int enabled;
} run_window_button_t;

typedef struct {
    int x, y, w, h;
    int panel_x, panel_y, panel_w, panel_h;
    int view_x, view_y, view_w, view_h;
    int inside;
} run_window_view_t;

typedef struct {
    void (*content_size)(int *width, int *height);
    int (*integer_scale)(void);
    int (*toolbar)(run_window_button_t *buttons);
    void (*button_clicked)(int index);
    void (*closed)(void);
    void (*frame_update)(const run_window_view_t *view);
    void (*draw_content)(const run_window_view_t *view);
    void (*draw_extra)(const run_window_view_t *view);
    const char *(*overlay_label)(void);
    float (*overlay_fps)(void);
} run_window_source_t;

void run_window_open(const run_window_source_t *source);
void run_window_close(void);
int run_window_is_open(void);

#endif
