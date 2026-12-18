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

#ifndef UI_THEME_H
#define UI_THEME_H

typedef struct {
    unsigned char r, g, b, a;
} ui_color_t;

typedef struct {
    ui_color_t black_muted;
    ui_color_t gray_muted;
    ui_color_t button_blue;
    ui_color_t viewport_black;
    ui_color_t panel_bg;
    ui_color_t hover_blue;
    ui_color_t header;
    ui_color_t accent_bright;
    ui_color_t backdrop;
    ui_color_t surface_base;
    ui_color_t surface_raised;
    ui_color_t surface_panel;
    ui_color_t surface_control;
    ui_color_t surface_border;
    ui_color_t border_strong;
    ui_color_t scroll_track;
    ui_color_t scroll_thumb;
    ui_color_t text_bright;
    ui_color_t text_primary;
    ui_color_t text_muted;
    ui_color_t text_faint;
    ui_color_t text_disabled;
    ui_color_t selection;
    ui_color_t info;
    ui_color_t code_cyan;
    ui_color_t success;
    ui_color_t warning;
    ui_color_t warning_soft;
    ui_color_t danger;
    ui_color_t danger_soft;
    ui_color_t danger_bg;
    ui_color_t icon;
    ui_color_t on_accent;
} ui_palette_t;

extern ui_palette_t g_ui_palette;

#define UI_RGB(color) (color).r, (color).g, (color).b

#define UI_COLOR_BLACK_MUTED (g_ui_palette.black_muted)
#define UI_COLOR_GRAY_MUTED (g_ui_palette.gray_muted)
#define UI_COLOR_BUTTON_BLUE (g_ui_palette.button_blue)
#define UI_COLOR_VIEWPORT_BLACK (g_ui_palette.viewport_black)
#define UI_COLOR_PANEL_BG (g_ui_palette.panel_bg)
#define UI_COLOR_HOVER_BLUE (g_ui_palette.hover_blue)
#define UI_COLOR_HEADER (g_ui_palette.header)
#define UI_COLOR_ACCENT_BRIGHT (g_ui_palette.accent_bright)
#define UI_COLOR_BACKDROP (g_ui_palette.backdrop)
#define UI_COLOR_SURFACE_BASE (g_ui_palette.surface_base)
#define UI_COLOR_SURFACE_RAISED (g_ui_palette.surface_raised)
#define UI_COLOR_SURFACE_PANEL (g_ui_palette.surface_panel)
#define UI_COLOR_SURFACE_CONTROL (g_ui_palette.surface_control)
#define UI_COLOR_SURFACE_BORDER (g_ui_palette.surface_border)
#define UI_COLOR_BORDER_STRONG (g_ui_palette.border_strong)
#define UI_COLOR_SCROLL_TRACK (g_ui_palette.scroll_track)
#define UI_COLOR_SCROLL_THUMB (g_ui_palette.scroll_thumb)
#define UI_COLOR_TEXT_BRIGHT (g_ui_palette.text_bright)
#define UI_COLOR_TEXT_PRIMARY (g_ui_palette.text_primary)
#define UI_COLOR_TEXT_MUTED (g_ui_palette.text_muted)
#define UI_COLOR_TEXT_FAINT (g_ui_palette.text_faint)
#define UI_COLOR_TEXT_DISABLED (g_ui_palette.text_disabled)
#define UI_COLOR_SELECTION (g_ui_palette.selection)
#define UI_COLOR_INFO (g_ui_palette.info)
#define UI_COLOR_CODE_CYAN (g_ui_palette.code_cyan)
#define UI_COLOR_SUCCESS (g_ui_palette.success)
#define UI_COLOR_WARNING (g_ui_palette.warning)
#define UI_COLOR_WARNING_SOFT (g_ui_palette.warning_soft)
#define UI_COLOR_DANGER (g_ui_palette.danger)
#define UI_COLOR_DANGER_SOFT (g_ui_palette.danger_soft)
#define UI_COLOR_DANGER_BG (g_ui_palette.danger_bg)
#define UI_COLOR_ICON (g_ui_palette.icon)
#define UI_COLOR_ON_ACCENT (g_ui_palette.on_accent)

ui_color_t ui_theme_grey(int level);
ui_color_t ui_theme_text_on(ui_color_t fill);

int ui_theme_count(void);
const char *ui_theme_id(int index);
const char *ui_theme_name(int index);
void ui_theme_preview_mode(int index, int light, ui_color_t *base, ui_color_t *panel, ui_color_t *header, ui_color_t *accent);
void ui_theme_preview(int index, ui_color_t *base, ui_color_t *panel, ui_color_t *header, ui_color_t *accent);
int ui_theme_current(void);
void ui_theme_set(int index);
void ui_theme_set_by_id(const char *id);
unsigned ui_theme_revision(void);

enum { UI_MODE_SYSTEM = 0, UI_MODE_LIGHT = 1, UI_MODE_DARK = 2 };

int ui_theme_mode(void);
int ui_theme_is_light(void);
const char *ui_theme_mode_id(int mode);
void ui_theme_set_mode(int mode);
void ui_theme_set_mode_by_id(const char *id);
void ui_theme_update_system(void);

#endif
