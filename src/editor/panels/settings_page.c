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

#include <stdio.h>
#include <string.h>

#include "core/engine_settings.h"
#include "core/i18n.h"
#include "editor/panels/settings_page.h"
#include "editor/ui/base.h"
#include "editor/ui/draw_kit.h"
#include "editor/ui/icon_atlas.h"
#include "editor/ui/theme.h"
#include "editor/ui/scrollbar.h"
#include "packages/package_manager.h"
#include "platform/common/window.h"

#define SIDEBAR_W 190
#define TOP_H 56
#define ROW_H 44
#define CATEGORY_COUNT 6

typedef enum { CAT_GENERAL, CAT_INTERFACE, CAT_THEME, CAT_EDITOR, CAT_PACKAGES, CAT_ABOUT } category_t;

static const char *g_categories[CATEGORY_COUNT] = {"General", "Interface", "Theme", "Editor", "Packages", "About"};
static const int g_scale_options[] = {75, 100, 125, 150, 175, 200};
#define SCALE_OPTION_COUNT 6

static int g_category;
static int g_close;
static int g_scroll;
static int g_scroll_drag;
static int g_content_h;
static float g_fade = 0.0f;
static float g_indicator_y = -1.0f;
static float g_swatch_anim[32];

void settings_page_open(void) {
    g_category = CAT_GENERAL;
    g_close = 0;
    g_scroll = 0;
    g_fade = 1.0f;
    g_indicator_y = -1.0f;
    package_refresh_states();
}

int settings_page_wants_close(void) {
    int v = g_close;
    g_close = 0;
    return v;
}

static void text_c(const char *s, int size, int x, int y, const ui_color_t *c) {
    ui_kit_text(tr(s), size, x, y, c->r, c->g, c->b);
}

static int draw_section_title(const char *s, int x, int y) {
    ui_color_t c = UI_COLOR_TEXT_BRIGHT;
    text_c(s, 20, x, y, &c);
    return y + 38;
}

static int choice_button(const char *label, int x, int y, int w, int selected) {
    int h = 34;
    int hover = ui_kit_hover(x, y, w, h);
    int pressed = hover && window_mouse_left_down();
    float a = ui_kit_anim_value(((unsigned)x * 73856093u) ^ ((unsigned)y * 19349663u) ^ 0x51u, hover);
    ui_color_t fill = selected ? UI_COLOR_BUTTON_BLUE : ui_kit_blend(UI_COLOR_SURFACE_CONTROL, UI_COLOR_SURFACE_BORDER, a);
    ui_color_t border = selected ? UI_COLOR_ACCENT_BRIGHT : ui_kit_blend(UI_COLOR_SURFACE_BORDER, UI_COLOR_SCROLL_THUMB, a);
    if (pressed) fill = selected ? UI_COLOR_HOVER_BLUE : UI_COLOR_SURFACE_RAISED;
    ui_kit_round_box(x, y, w, h, 7, UI_RGB(fill), UI_RGB(border));
    int tw = ui_kit_text_width(label, 14), th = ui_kit_text_height(label, 14);
    ui_kit_text(label, 14, x + (w - tw) / 2, y + (h - th) / 2 + (pressed ? 1 : 0), UI_RGB(UI_COLOR_TEXT_BRIGHT));
    return ui_kit_clicked(x, y, w, h);
}

static int g_language_changed = 0;

static int draw_general(int x, int y, int w) {
    ui_color_t muted = UI_COLOR_TEXT_MUTED;
    y = draw_section_title("Language", x, y);
    text_c("Choose the language used by the engine.", 14, x, y, &muted);
    y += 30;
    int cx = x;
    for (int i = 0; i < i18n_language_count(); i++) {
        const char *name = i18n_language_name(i);
        int bw = ui_kit_text_width(name, 14) + 36;
        if (bw < 110) bw = 110;
        if (cx + bw > x + w && cx > x) { cx = x; y += 42; }
        if (choice_button(name, cx, y, bw, strcmp(i18n_current_language(), i18n_language_code(i)) == 0)) {
            i18n_set_language(i18n_language_code(i));
            engine_settings_set_language(i18n_language_code(i));
            g_language_changed = 1;
        }
        cx += bw + 10;
    }
    y += 52;
    text_c("More languages can be added from the languages folder.", 13, x, y, &muted);
    if (g_language_changed) {
        y += 28;
        text_c("Restart the engine to apply the language everywhere.", 13, x, y, &muted);
    }
    return y + 40;
}

static int draw_interface(int x, int y, int w) {
    ui_color_t muted = UI_COLOR_TEXT_MUTED;
    y = draw_section_title("Interface size", x, y);
    text_c("Makes everything larger or smaller. The default is chosen for your screen.", 14, x, y, &muted);
    y += 30;
    int current = engine_settings_get()->ui_scale_percent;
    if (current == 0) current = 100;
    int cx = x;
    for (int i = 0; i < SCALE_OPTION_COUNT; i++) {
        char label[16];
        snprintf(label, sizeof(label), "%d%%", g_scale_options[i]);
        int bw = 84;
        if (cx + bw > x + w && cx > x) { cx = x; y += 42; }
        if (choice_button(label, cx, y, bw, current == g_scale_options[i])) {
            engine_settings_set_ui_scale(g_scale_options[i]);
            window_set_ui_scale_percent(g_scale_options[i]);
        }
        cx += bw + 10;
    }
    return y + 52;
}

static int draw_theme(int x, int y, int w) {
    ui_color_t muted = UI_COLOR_TEXT_MUTED;
    int count = ui_theme_count(), gap = 12, cols, cell_w, cell_h = 78, label_h = 22;
    y = draw_section_title("Theme", x, y);
    text_c("Pick the colours of the whole engine. The change applies immediately.", 14, x, y, &muted);
    y += 34;
    cols = (w + gap) / (104 + gap);
    if (cols < 2) cols = 2;
    if (cols > 5) cols = 5;
    cell_w = (w - gap * (cols - 1)) / cols;
    if (cell_w > 132) cell_w = 132;
    for (int i = 0; i < count; i++) {
        int col = i % cols, row = i / cols;
        int cx = x + col * (cell_w + gap), cy = y + row * (cell_h + label_h + gap);
        int hover = ui_kit_hover(cx, cy, cell_w, cell_h + label_h);
        int selected = i == ui_theme_current();
        ui_color_t base, panel, header, accent;
        float a;
        int lift, inner_x, inner_y, inner_w;
        ui_theme_preview(i, &base, &panel, &header, &accent);
        g_swatch_anim[i] = ui_kit_approach(g_swatch_anim[i], hover ? 1.0f : 0.0f, 8.0f);
        a = g_swatch_anim[i];
        lift = (int)(a * 3.0f + 0.5f);
        cy -= lift;
        {
            ui_color_t border = selected ? accent : ui_kit_blend(UI_COLOR_SURFACE_BORDER, UI_COLOR_SCROLL_THUMB, a);
            ui_kit_round_box(cx, cy, cell_w, cell_h, 10, UI_RGB(base), UI_RGB(border));
            if (selected) ui_kit_round_box(cx + 1, cy + 1, cell_w - 2, cell_h - 2, 9, UI_RGB(base), UI_RGB(accent));
        }
        inner_x = cx + 8; inner_y = cy + 8; inner_w = cell_w - 16;
        ui_kit_fill_corners(inner_x, inner_y, inner_w, 12, 4, 1, 1, header.r, header.g, header.b, 255);
        ui_kit_fill_corners(inner_x + 4, inner_y + 4, 14, 4, 2, 1, 1, accent.r, accent.g, accent.b, 255);
        ui_kit_fill_corners(inner_x, inner_y + 17, inner_w * 32 / 100, cell_h - 16 - 17 - 4, 4, 1, 1, panel.r, panel.g, panel.b, 255);
        ui_kit_fill_corners(inner_x + inner_w * 32 / 100 + 6, inner_y + 17, inner_w - inner_w * 32 / 100 - 6, 14, 4, 1, 1, panel.r, panel.g, panel.b, 255);
        ui_kit_fill_corners(inner_x + inner_w * 32 / 100 + 6, inner_y + 35, (inner_w - inner_w * 32 / 100 - 6) * 60 / 100, 8, 4, 1, 1, accent.r, accent.g, accent.b, 255);
        if (selected) {
            int d = 20;
            ui_kit_fill_corners(cx + cell_w - d - 6, cy + cell_h - d - 6, d, d, d / 2, 1, 1, accent.r, accent.g, accent.b, 255);
            icon_atlas_draw_tinted(ICON_check, cx + cell_w - d - 6 + 4, cy + cell_h - d - 6 + 4, d - 8, 16, 18, 22);
        }
        {
            const char *name = tr(ui_theme_name(i));
            int tw = ui_kit_text_width(name, 12);
            ui_color_t nc = selected ? UI_COLOR_TEXT_BRIGHT : ui_kit_blend(UI_COLOR_TEXT_MUTED, UI_COLOR_TEXT_BRIGHT, a);
            ui_kit_text(name, 12, cx + (cell_w - tw) / 2, cy + cell_h + 5 + lift, UI_RGB(nc));
        }
        if (ui_kit_clicked(cx, cy, cell_w, cell_h + label_h)) {
            ui_theme_set(i);
            engine_settings_set_theme(ui_theme_id(i));
        }
    }
    {
        int rows = (count + cols - 1) / cols;
        y += rows * (cell_h + label_h + gap);
    }
    return y + 20;
}

static int draw_editor(int x, int y, int w) {
    static const int options[] = {0, 30, 60, 120, 300};
    static const char *labels[] = {"Off", "30 s", "1 min", "2 min", "5 min"};
    ui_color_t muted = UI_COLOR_TEXT_MUTED;
    y = draw_section_title("Autosave", x, y);
    text_c("Saves open scenes and scripts automatically at this interval.", 14, x, y, &muted);
    y += 30;
    int current = engine_settings_get()->autosave_seconds;
    int cx = x;
    for (int i = 0; i < 5; i++) {
        int bw = 84;
        if (cx + bw > x + w && cx > x) { cx = x; y += 42; }
        if (choice_button(tr(labels[i]), cx, y, bw, current == options[i])) engine_settings_set_autosave(options[i]);
        cx += bw + 10;
    }
    y += 52;
    text_c("Ctrl+S saves the current scene or script. Ctrl+Shift+S saves everything.", 13, x, y, &muted);
    return y + 40;
}

static int draw_packages(int x, int y, int w) {
    ui_color_t muted = UI_COLOR_TEXT_MUTED;
    ui_color_t bright = UI_COLOR_TEXT_PRIMARY;
    y = draw_section_title("Installed packages", x, y);
    text_c("Remove a package to free up storage. You can install it again later.", 14, x, y, &muted);
    y += 34;
    int busy = package_is_busy();
    for (int p = 0; p < PKG_PLATFORM_COUNT; p++) {
        pkg_state_t st = package_platform_state(p);
        ui_kit_rect(x, y, w, ROW_H, 8, UI_RGB(UI_COLOR_SURFACE_PANEL));
        ui_kit_text(package_platform_name(p), 15, x + 16, y + (ROW_H - 18) / 2, bright.r, bright.g, bright.b);
        const char *state = st == PKG_STATE_INSTALLED ? "Installed" :
                            st == PKG_STATE_PARTIAL ? "Partly installed" :
                            st == PKG_STATE_UNAVAILABLE ? "Unavailable" : "Not installed";
        const ui_color_t *sc = st == PKG_STATE_INSTALLED ? &UI_COLOR_SUCCESS : &UI_COLOR_TEXT_FAINT;
        int removable = (st == PKG_STATE_INSTALLED || st == PKG_STATE_PARTIAL) && !busy;
        int bw = 100;
        int bx = x + w - bw - 10;
        const char *translated = tr(state);
        ui_kit_text(translated, 13, bx - ui_kit_text_width(translated, 13) - 16, y + (ROW_H - 16) / 2, sc->r, sc->g, sc->b);
        if (st == PKG_STATE_INSTALLED || st == PKG_STATE_PARTIAL) {
            ui_kit_button(tr("Uninstall"), bx, y + 6, bw, ROW_H - 12, removable, 0);
            if (removable && ui_kit_clicked(bx, y + 6, bw, ROW_H - 12)) package_uninstall_platform(p);
        }
        y += ROW_H + 8;
    }
    return y + 10;
}

static int draw_about(int x, int y, int w) {
    (void)w;
    ui_color_t muted = UI_COLOR_TEXT_MUTED;
    y = draw_section_title("Rebax Engine", x, y);
    text_c("Copyright (c) 2026 PS2HomeDeveloper", 14, x, y, &muted);
    y += 26;
    text_c("Released under the Mozilla Public License 2.0.", 14, x, y, &muted);
    return y + 40;
}

void settings_page_update_and_draw(int window_w, int window_h) {
    window_clear(UI_RGB(UI_COLOR_BLACK_MUTED));

    int cx = SIDEBAR_W + 28;
    int cw = window_w - cx - 28;
    if (cw < 160) cw = 160;
    int view_h = window_h - TOP_H;
    ui_scrollbar_update(&g_scroll, &g_scroll_drag, SIDEBAR_W, window_w - SIDEBAR_W, TOP_H, view_h,
                        g_content_h, 40);

    int y = TOP_H + 24 - g_scroll;
    int end;
    switch (g_category) {
        case CAT_GENERAL: end = draw_general(cx, y, cw); break;
        case CAT_INTERFACE: end = draw_interface(cx, y, cw); break;
        case CAT_THEME: end = draw_theme(cx, y, cw); break;
        case CAT_EDITOR: end = draw_editor(cx, y, cw); break;
        case CAT_PACKAGES: end = draw_packages(cx, y, cw); break;
        default: end = draw_about(cx, y, cw); break;
    }
    int content_h = end - (TOP_H - g_scroll) + 24;
    g_content_h = content_h;
    int max_scroll = content_h > view_h ? content_h - view_h : 0;
    if (g_scroll > max_scroll) g_scroll = max_scroll;

    ui_scrollbar_draw(g_scroll, SIDEBAR_W, window_w - SIDEBAR_W, TOP_H, view_h, content_h);
    if (g_fade > 0.0f) {
        g_fade = ui_kit_approach(g_fade, 0.0f, 6.0f);
        window_fill_rect_alpha(SIDEBAR_W, TOP_H, window_w - SIDEBAR_W, view_h, UI_RGB(UI_COLOR_BLACK_MUTED), (unsigned char)(g_fade * 255.0f));
    }
    window_fill_rect(0, 0, SIDEBAR_W, window_h, UI_RGB(UI_COLOR_SURFACE_PANEL));
    window_fill_rect(SIDEBAR_W - 1, TOP_H, 1, window_h - TOP_H, UI_RGB(UI_COLOR_SURFACE_BORDER));
    window_fill_rect(0, 0, window_w, TOP_H, UI_RGB(UI_COLOR_SURFACE_RAISED));
    window_fill_rect(0, TOP_H - 1, window_w, 1, UI_RGB(UI_COLOR_SURFACE_BORDER));

    ui_kit_button(tr("Back"), 12, 11, 90, 34, 1, 0);
    if (ui_kit_clicked(12, 11, 90, 34)) g_close = 1;
    const char *title = tr("Settings");
    ui_kit_text(title, 20, (window_w - ui_kit_text_width(title, 20)) / 2, (TOP_H - 24) / 2, UI_RGB(UI_COLOR_TEXT_BRIGHT));

    static const int icons[CATEGORY_COUNT] = {ICON_settings, ICON_menu, ICON_palette, ICON_code, ICON_storage, ICON_file};
    int base_y = TOP_H + 12;
    float target_y = (float)(base_y + g_category * 46);
    if (g_indicator_y < 0.0f) g_indicator_y = target_y;
    {
        float dt = window_get_delta_time();
        if (dt > 0.05f) dt = 0.05f;
        g_indicator_y += (target_y - g_indicator_y) * (dt * 16.0f > 1.0f ? 1.0f : dt * 16.0f);
    }
    ui_kit_round_box(8, (int)(g_indicator_y + 0.5f), SIDEBAR_W - 16, 40, 7, UI_RGB(UI_COLOR_BUTTON_BLUE), UI_RGB(UI_COLOR_BUTTON_BLUE));
    int cy = base_y;
    for (int i = 0; i < CATEGORY_COUNT; i++) {
        int sel = (g_category == i);
        int hover = ui_kit_hover(8, cy, SIDEBAR_W - 16, 40);
        float a = ui_kit_anim_value(0xC0DE0000u + (unsigned)i, hover && !sel);
        if (a > 0.01f && !sel) ui_kit_fill_corners(8, cy, SIDEBAR_W - 16, 40, 7, 1, 1, UI_COLOR_SURFACE_CONTROL.r, UI_COLOR_SURFACE_CONTROL.g, UI_COLOR_SURFACE_CONTROL.b, (int)(a * 255.0f));
        {
            ui_color_t ic = sel ? UI_COLOR_TEXT_BRIGHT : ui_kit_blend(UI_COLOR_TEXT_MUTED, UI_COLOR_TEXT_BRIGHT, a);
            icon_atlas_draw_tinted(icons[i], 20, cy + 11, 18, ic.r, ic.g, ic.b);
            const char *label = tr(g_categories[i]);
            ui_kit_text(label, 15, 48, cy + (40 - ui_kit_text_height(label, 15)) / 2, UI_RGB(ic));
        }
        if (ui_kit_clicked(8, cy, SIDEBAR_W - 16, 40) && g_category != i) { g_category = i; g_scroll = 0; g_fade = 1.0f; }
        cy += 46;
    }
}
