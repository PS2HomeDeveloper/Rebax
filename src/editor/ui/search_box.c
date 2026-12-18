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

#include <string.h>

#include "core/i18n.h"
#include "editor/ui/search_box.h"
#include "editor/ui/draw_kit.h"
#include "editor/ui/font.h"
#include "editor/ui/icon_atlas.h"
#include "editor/ui/theme.h"
#include "platform/common/window.h"

int ui_search_box(text_field_t *field, int x, int y, int w, int h, const char *placeholder, int interactive) {
    int text_x = x + h / 2 + 22;
    int clear_w = field->text[0] != '\0' ? h - 6 : 0;
    int area = w - (text_x - x) - clear_w - 10;
    int clear_x = x + w - clear_w - 4;
    if (interactive) {
        if (clear_w > 0 && ui_kit_clicked(clear_x, y + 3, clear_w, h - 6)) {
            field->text[0] = '\0';
            field->cursor_pos = 0;
            field->scroll_offset = 0;
            field->focused = 1;
        } else {
            text_field_update(field, text_x, y, area, h, area);
        }
        if (field->focused) window_start_text_input();
        if (ui_kit_hover(x, y, w, h)) window_set_cursor(3);
    }
    ui_kit_round_box(x, y, w, h, h / 2, UI_RGB(UI_COLOR_SURFACE_BASE),
                     UI_RGB(field->focused ? UI_COLOR_ACCENT_BRIGHT : UI_COLOR_SURFACE_BORDER));
    icon_atlas_draw_tinted(ICON_search, x + h / 2 - 2, y + (h - 16) / 2, 16, UI_RGB(UI_COLOR_TEXT_MUTED));
    {
        char fitted[TEXT_FIELD_MAX_LEN];
        int tw = 0, ox = 0, caret_offset = 0;
        fitted[0] = '\0';
        if (field->text[0] != '\0') {
            ui_kit_fit_text(field->text, 14, area, fitted, (int)sizeof(fitted));
            tw = ui_kit_text_width(fitted, 14);
            ox = (font_text_is_rtl(fitted) && tw <= area) ? area - tw : 0;
            ui_kit_text(fitted, 14, text_x + ox, y + (h - ui_kit_text_height(fitted, 14)) / 2, UI_RGB(UI_COLOR_TEXT_BRIGHT));
            caret_offset = strcmp(fitted, field->text) == 0
                           ? font_caret_x(field->text, FONT_WEIGHT_REGULAR, 14, field->cursor_pos) : tw;
        } else {
            ui_kit_text(placeholder, 13, text_x, y + (h - ui_kit_text_height("Ag", 13)) / 2, UI_RGB(UI_COLOR_TEXT_DISABLED));
        }
        if (field->focused && text_field_caret_visible(field)) {
            window_fill_rect(text_x + ox + caret_offset + 1, y + (h - 18) / 2, 2, 18, UI_RGB(UI_COLOR_ACCENT_BRIGHT));
        }
        if (field->text[0] != '\0') {
            int hover = interactive && ui_kit_hover(clear_x, y + 3, clear_w, h - 6);
            ui_color_t c = hover ? UI_COLOR_TEXT_BRIGHT : UI_COLOR_TEXT_MUTED;
            icon_atlas_draw_tinted(ICON_close, clear_x + (clear_w - 14) / 2, y + (h - 14) / 2, 14, UI_RGB(c));
        }
    }
    return field->focused;
}
