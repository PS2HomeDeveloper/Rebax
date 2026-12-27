/*
 *  ____  _____ ____    _    __  __
 * |  _ \| ____| __ )  / \   \ \/ /
 * | |_) | _| | _ \ / _ \   \  /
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

#include "editor/ui/slider.h"
#include "editor/ui/kit.h"
#include "platform/common/window.h"

static unsigned g_active = 0;

int ui_slider(unsigned id, int x, int y, int w, int value, int min, int max) {
    int track_y = y + 13, hit_h = 32;
    int hover = ui_kit_hover(x - 8, y, w + 16, hit_h);
    int range = max - min;
    int knob_x;
    float fraction;
    if (range < 1) range = 1;
    if (g_active == 0 && hover && window_mouse_left_just_pressed()) g_active = id;
    if (g_active == id) {
        if (window_mouse_left_down()) {
            float f = (float)(window_mouse_x() - x) / (float)(w > 1 ? w : 1);
            if (f < 0.0f) f = 0.0f;
            if (f > 1.0f) f = 1.0f;
            value = min + (int)(f * (float)range + 0.5f);
        } else {
            g_active = 0;
        }
    }
    fraction = (float)(value - min) / (float)range;
    if (fraction < 0.0f) fraction = 0.0f;
    if (fraction > 1.0f) fraction = 1.0f;
    knob_x = x + (int)(fraction * (float)w);
    ui_kit_rect(x, track_y, w, 6, 3, UI_RGB(UI_COLOR_SURFACE_CONTROL));
    ui_kit_rect(x, track_y, knob_x - x, 6, 3, UI_RGB(UI_COLOR_BUTTON_BLUE));
    ui_kit_circle(knob_x - 9, y + 7, 18, UI_RGB(g_active == id || hover ? UI_COLOR_ACCENT_BRIGHT : UI_COLOR_TEXT_BRIGHT));
    return value;
}
