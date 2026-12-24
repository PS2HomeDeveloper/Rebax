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

#include <stdlib.h>
#include <string.h>

#include "editor/ui/tabs.h"
#include "editor/ui/common.h"
#include "editor/ui/theme.h"
#include "editor/ui/kit.h"

static void free_cache(ui_tab_cache_t *cache) {
    if (cache->label_tex != NULL) window_destroy_texture(cache->label_tex);
    free(cache->label);
    memset(cache, 0, sizeof(*cache));
}

ui_tabs_style_t ui_tabs_default_style(void) {
    ui_tabs_style_t style = {26, 12, 8, 16, 13, 0};
    return style;
}

void ui_tabs_init(ui_tabs_t *tabs, int capacity, const ui_tabs_style_t *style) {
    if (tabs == NULL) return;
    memset(tabs, 0, sizeof(*tabs));
    if (capacity < 1) capacity = 1;
    tabs->cache = calloc((size_t)capacity, sizeof(*tabs->cache));
    tabs->capacity = tabs->cache ? capacity : 0;
    tabs->hover_anim = calloc((size_t)capacity, sizeof(float));
    tabs->hovered_close = -1;
    tabs->style = style ? *style : ui_tabs_default_style();
    tabs->selected_index = -1;
    tabs->hovered_index = -1;
    tabs->clicked_index = -1;
    tabs->close_clicked_index = -1;
    tabs->ready = 1;
}

static void cache_label(ui_tabs_t *tabs, int index, const ui_tab_item_t *item) {
    if (index < 0 || index >= tabs->capacity) return;
    ui_tab_cache_t *cache = &tabs->cache[index];
    if (tabs->revision_seen != ui_theme_revision()) free_cache(cache);
    const char *label = (item && item->label) ? item->label : "";
    if (cache->label != NULL && strcmp(cache->label, label) == 0 && cache->closable == item->closable) return;
    free_cache(cache);
    cache->label = strdup(label);
    cache->closable = item->closable;
    cache->label_tex = ui_make_text_texture(label, FONT_WEIGHT_REGULAR, tabs->style.font_pixel_size,
                                             &cache->label_w, &cache->label_h);
}

void ui_tabs_set_items(ui_tabs_t *tabs, const ui_tab_item_t *items, int item_count) {
    if (tabs == NULL || !tabs->ready) return;
    if (item_count < 0) item_count = 0;
    if (item_count > tabs->capacity) item_count = tabs->capacity;
    if (tabs->revision_seen != ui_theme_revision() && tabs->close_tex != NULL) {
        window_destroy_texture(tabs->close_tex);
        tabs->close_tex = NULL;
    }
    for (int i = 0; i < item_count; i++) cache_label(tabs, i, &items[i]);
    tabs->revision_seen = ui_theme_revision();
    for (int i = item_count; i < tabs->item_count; i++) free_cache(&tabs->cache[i]);
    tabs->items = (ui_tab_item_t *)items;
    tabs->item_count = item_count;
    if (tabs->selected_index >= item_count) tabs->selected_index = -1;
}

void ui_tabs_set_selected(ui_tabs_t *tabs, int index) {
    if (tabs == NULL) return;
    tabs->selected_index = (index >= 0 && index < tabs->item_count) ? index : -1;
}

static int segment_width(const ui_tabs_t *tabs, int index) {
    const ui_tab_cache_t *cache = &tabs->cache[index];
    return tabs->style.padding_x * 2 + cache->label_w +
           (cache->closable ? tabs->style.label_gap + tabs->style.close_size : 0);
}

static void ensure_close_texture(ui_tabs_t *tabs) {
    if (tabs->close_tex != NULL) return;
    tabs->close_tex = ui_make_text_texture("x", FONT_WEIGHT_REGULAR, tabs->style.font_pixel_size,
                                            &tabs->close_w, &tabs->close_h);
}

#define TABS_LEFT_PAD 6
#define TABS_GAP 2

void ui_tabs_update(ui_tabs_t *tabs, int x, int y, int w) {
    if (tabs == NULL || !tabs->ready) return;
    tabs->clicked_index = -1;
    tabs->close_clicked_index = -1;
    tabs->hovered_index = -1;
    tabs->hovered_close = -1;
    int mx = window_mouse_x(), my = window_mouse_y();
    int tab_x = x + TABS_LEFT_PAD;
    for (int i = 0; i < tabs->item_count; i++) {
        int width = segment_width(tabs, i);
        if (tab_x >= x + w) break;
        if (ui_point_in_rect(mx, my, tab_x, y, width, tabs->style.height)) {
            tabs->hovered_index = i;
            int close_x = tab_x + width - tabs->style.padding_x - tabs->style.close_size;
            int on_close = tabs->cache[i].closable && ui_point_in_rect(mx, my, close_x - 3, y, tabs->style.close_size + 6, tabs->style.height);
            if (on_close) tabs->hovered_close = i;
            if (window_mouse_left_just_pressed()) {
                if (on_close) {
                    tabs->close_clicked_index = i;
                } else {
                    tabs->selected_index = i;
                    tabs->clicked_index = i;
                }
            }
        }
        tab_x += width + TABS_GAP;
    }
}

int ui_tabs_end_x(const ui_tabs_t *tabs, int x, int w) {
    int tab_x = x + TABS_LEFT_PAD;
    if (tabs == NULL || !tabs->ready) return tab_x;
    for (int i = 0; i < tabs->item_count; i++) {
        if (tab_x >= x + w) break;
        tab_x += segment_width(tabs, i) + TABS_GAP;
    }
    return tab_x;
}

void ui_tabs_draw(const ui_tabs_t *tabs, int x, int y, int w) {
    if (tabs == NULL || !tabs->ready || w <= 0) return;
    int tab_x = x + TABS_LEFT_PAD;
    int height = tabs->style.height;
    for (int i = 0; i < tabs->item_count; i++) {
        const ui_tab_cache_t *cache = &tabs->cache[i];
        int width = segment_width(tabs, i);
        if (tab_x >= x + w) break;
        int selected = i == tabs->selected_index;
        int hovered = i == tabs->hovered_index;
        float *anim = tabs->hover_anim != NULL ? &tabs->hover_anim[i] : NULL;
        float level = 0.0f;
        if (anim != NULL) { *anim = ui_kit_approach(*anim, hovered ? 1.0f : 0.0f, 8.0f); level = *anim; }
        else level = hovered ? 1.0f : 0.0f;
        ui_color_t label_color = selected ? UI_COLOR_TEXT_BRIGHT : ui_kit_blend(UI_COLOR_TEXT_MUTED, UI_COLOR_TEXT_BRIGHT, level);
        if (tabs->style.flat) {
            if (level > 0.01f && !selected) window_fill_rect_alpha(tab_x, y + 3, width, height - 6, UI_RGB(UI_COLOR_SURFACE_CONTROL), (unsigned char)(level * 150));
            if (selected) window_fill_rect(tab_x + 5, y + 1, width - 10, 2, UI_RGB(UI_COLOR_ACCENT_BRIGHT));
        } else if (selected) {
            ui_kit_fill_corners(tab_x, y + 1, width, height - 1, 5, 1, 0, UI_RGB(UI_COLOR_PANEL_BG), 255);
            window_fill_rect(tab_x + 5, y + 1, width - 10, 2, UI_RGB(UI_COLOR_ACCENT_BRIGHT));
        } else if (level > 0.01f) {
            ui_kit_fill_corners(tab_x, y + 3, width, height - 4, 5, 1, 0, UI_RGB(UI_COLOR_SURFACE_CONTROL), (int)(level * 170));
        }
        if (cache->label_tex != NULL) {
            window_draw_texture_tinted(cache->label_tex, tab_x + tabs->style.padding_x,
                                       y + (height - cache->label_h) / 2 + 1,
                                       cache->label_w, cache->label_h, UI_RGB(label_color));
        }
        if (cache->closable) {
            ui_tabs_t *mutable_tabs = (ui_tabs_t *)tabs;
            ensure_close_texture(mutable_tabs);
            if (mutable_tabs->close_tex != NULL) {
                int close_x = tab_x + width - tabs->style.padding_x - tabs->style.close_size;
                int close_y = y + (height - tabs->style.close_size) / 2 + 1;
                int over = i == tabs->hovered_close;
                if (over) ui_kit_fill_corners(close_x, close_y, tabs->style.close_size, tabs->style.close_size, 4, 1, 1, UI_RGB(UI_COLOR_SURFACE_BORDER), 255);
                ui_color_t close_color = over ? UI_COLOR_TEXT_BRIGHT : (selected ? UI_COLOR_TEXT_MUTED : UI_COLOR_TEXT_FAINT);
                window_draw_texture_tinted(mutable_tabs->close_tex,
                                           close_x + (tabs->style.close_size - mutable_tabs->close_w) / 2,
                                           close_y + (tabs->style.close_size - mutable_tabs->close_h) / 2,
                                           mutable_tabs->close_w, mutable_tabs->close_h, UI_RGB(close_color));
            }
        }
        tab_x += width + TABS_GAP;
    }
}

int ui_tabs_clicked_index(const ui_tabs_t *tabs) { return tabs ? tabs->clicked_index : -1; }
int ui_tabs_close_clicked_index(const ui_tabs_t *tabs) { return tabs ? tabs->close_clicked_index : -1; }

void ui_tabs_shutdown(ui_tabs_t *tabs) {
    if (tabs == NULL) return;
    for (int i = 0; i < tabs->capacity; i++) free_cache(&tabs->cache[i]);
    free(tabs->cache);
    free(tabs->hover_anim);
    if (tabs->close_tex != NULL) window_destroy_texture(tabs->close_tex);
    memset(tabs, 0, sizeof(*tabs));
}
