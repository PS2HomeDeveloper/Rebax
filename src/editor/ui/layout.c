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

#include "editor/ui/layout.h"
#include "editor/ui/draw_kit.h"
#include "platform/common/window.h"
#include "editor/ui/theme.h"

#define PANEL_RADIUS 6

void ui_layout_draw_panel(int x, int y, int w, int h, int tab_height) {
    if (w <= 2 || h <= 2) return;
    ui_kit_fill_corners(x, y, w, h, PANEL_RADIUS, 1, 1, UI_RGB(UI_COLOR_SURFACE_BORDER), 255);
    ui_kit_fill_corners(x + 1, y + 1, w - 2, h - 2, PANEL_RADIUS - 1, 1, 1, UI_RGB(UI_COLOR_PANEL_BG), 255);
    if (tab_height > h - 2) tab_height = h - 2;
    if (tab_height > 2) {
        ui_kit_fill_corners(x + 1, y + 1, w - 2, tab_height - 2, PANEL_RADIUS - 1, 1, 0, UI_RGB(UI_COLOR_HEADER), 255);
        window_fill_rect(x + 1, y + tab_height - 1, w - 2, 1, UI_RGB(UI_COLOR_SURFACE_BORDER));
    }
}

void ui_layout_draw_splitter(int x, int y, int w, int h, ui_splitter_visual_t state) {
    if (w <= 0 || h <= 0 || state == UI_SPLITTER_IDLE) return;
    const ui_color_t *color = state == UI_SPLITTER_ACTIVE ? &UI_COLOR_ACCENT_BRIGHT : &UI_COLOR_BUTTON_BLUE;
    int alpha = state == UI_SPLITTER_ACTIVE ? 255 : 200;
    if (w < h) window_fill_rect_alpha(x + (w - 2) / 2, y, 2, h, UI_RGB(*color), (unsigned char)alpha);
    else window_fill_rect_alpha(x, y + (h - 2) / 2, w, 2, UI_RGB(*color), (unsigned char)alpha);
}
