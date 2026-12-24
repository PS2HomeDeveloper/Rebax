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

#ifndef UI_TABS_H
#define UI_TABS_H

#include "platform/common/window.h"

typedef struct {
    const char *label;
    int closable;
} ui_tab_item_t;

typedef struct {
    int height;
    int padding_x;
    int label_gap;
    int close_size;
    int font_pixel_size;
    int flat;
} ui_tabs_style_t;

typedef struct {
    char *label;
    int closable;
    window_texture_t *label_tex;
    int label_w;
    int label_h;
} ui_tab_cache_t;

typedef struct {
    ui_tab_item_t *items;
    int item_count;
    ui_tab_cache_t *cache;
    int capacity;
    ui_tabs_style_t style;
    int selected_index;
    int hovered_index;
    int hovered_close;
    float *hover_anim;
    int clicked_index;
    int close_clicked_index;
    window_texture_t *close_tex;
    int close_w;
    int close_h;
    unsigned revision_seen;
    int ready;
} ui_tabs_t;

ui_tabs_style_t ui_tabs_default_style(void);
void ui_tabs_init(ui_tabs_t *tabs, int capacity, const ui_tabs_style_t *style);
void ui_tabs_set_items(ui_tabs_t *tabs, const ui_tab_item_t *items, int item_count);
void ui_tabs_set_selected(ui_tabs_t *tabs, int index);
int ui_tabs_clicked_index(const ui_tabs_t *tabs);
int ui_tabs_close_clicked_index(const ui_tabs_t *tabs);
void ui_tabs_update(ui_tabs_t *tabs, int x, int y, int w);
int ui_tabs_end_x(const ui_tabs_t *tabs, int x, int w);
void ui_tabs_draw(const ui_tabs_t *tabs, int x, int y, int w);
void ui_tabs_shutdown(ui_tabs_t *tabs);

#endif
