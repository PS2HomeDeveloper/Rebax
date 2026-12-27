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

#include "app/engine_settings.h"
#include "app/i18n.h"
#include "editor/screens/settings_page.h"
#include "editor/ui/common.h"
#include "editor/ui/kit.h"
#include "editor/ui/icon_atlas.h"
#include "editor/ui/scrollbar.h"
#include "editor/ui/slider.h"
#include "editor/development/3d/viewport_settings.h"
#include "editor/ui/search_box.h"
#include "editor/ui/text_field.h"
#include "editor/ui/theme.h"
#include "packages/package_manager.h"
#include "platform/common/system_theme.h"
#include "platform/common/window.h"

#define SIDEBAR_WIDE 190
#define SIDEBAR_COMPACT 64
#define TOP_H 56
#define ROW_H 44
#define CATEGORY_COUNT 6
#define GROUP_PAD 20
#define GROUP_GAP 16

typedef enum { CAT_GENERAL, CAT_APPEARANCE, CAT_EDITOR, CAT_RUN, CAT_PACKAGES, CAT_ABOUT } category_t;

typedef struct {
    int category;
    const char *title;
    const char *keywords;
    int (*draw)(int x, int y, int w);
} group_t;

static int draw_language(int x, int y, int w);
static int draw_scale(int x, int y, int w);
static int draw_mode(int x, int y, int w);
static int draw_colour(int x, int y, int w);
static int draw_viewport_3d(int x, int y, int w);
static int draw_run_window(int x, int y, int w);
static int draw_packages(int x, int y, int w);
static int draw_about(int x, int y, int w);

static const char *g_categories[CATEGORY_COUNT] = {"General", "Appearance", "Editor", "Run", "Packages", "About"};

static const group_t g_groups[] = {
    {CAT_GENERAL, "Language", "language lang translate arabic english لغة", draw_language},
    {CAT_APPEARANCE, "Interface size", "size scale zoom bigger smaller ui حجم", draw_scale},
    {CAT_APPEARANCE, "Appearance mode", "mode light dark system day night theme فاتح داكن وضع", draw_mode},
    {CAT_APPEARANCE, "Colour", "color colour theme palette accent لون", draw_colour},
    {CAT_EDITOR, "3D viewport", "3d viewport camera fov field of view near far clip speed movement mouse sensitivity zoom inertia cursor كاميرا عرض ثلاثي", draw_viewport_3d},
    {CAT_RUN, "Game window", "run window game inside editor separate native compiled نافذة تشغيل لعبة", draw_run_window},
    {CAT_PACKAGES, "Installed packages", "packages install uninstall storage platform حزم", draw_packages},
    {CAT_ABOUT, "Rebax Engine", "about version license copyright", draw_about}
};
#define GROUP_COUNT ((int)(sizeof(g_groups) / sizeof(g_groups[0])))

static const int g_scale_options[] = {75, 100, 125, 150, 175, 200};
#define SCALE_OPTION_COUNT 6

static int g_category;
static int g_close;
static int g_scroll;
static int g_scroll_drag;
static int g_content_h;
static int g_sidebar_w = SIDEBAR_WIDE;
static float g_fade = 0.0f;
static float g_indicator_y = -1.0f;
static float g_swatch_anim[32];
static float g_mode_anim[3];
static int g_group_h[GROUP_COUNT];
static text_field_t g_search;
static int g_search_ready;

void settings_page_open(void) {
    if (!g_search_ready) {
        text_field_init(&g_search);
        g_search_ready = 1;
    }
    g_search.text[0] = '\0';
    g_search.cursor_pos = 0;
    g_search.focused = 0;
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

static int choice_button(const char *label, int x, int y, int w, int selected) {
    int h = 34;
    int hover = ui_kit_hover(x, y, w, h);
    int pressed = hover && window_mouse_left_down();
    float a = ui_kit_anim_value(((unsigned)x * 73856093u) ^ ((unsigned)y * 19349663u) ^ 0x51u, hover);
    ui_color_t fill = selected ? UI_COLOR_BUTTON_BLUE : ui_kit_blend(UI_COLOR_SURFACE_CONTROL, UI_COLOR_SURFACE_BORDER, a);
    ui_color_t border = selected ? UI_COLOR_ACCENT_BRIGHT : ui_kit_blend(UI_COLOR_SURFACE_BORDER, UI_COLOR_SCROLL_THUMB, a);
    ui_color_t text = selected ? UI_COLOR_ON_ACCENT : UI_COLOR_TEXT_BRIGHT;
    if (pressed) fill = selected ? UI_COLOR_HOVER_BLUE : UI_COLOR_SURFACE_RAISED;
    ui_kit_round_box(x, y, w, h, 7, UI_RGB(fill), UI_RGB(border));
    int tw = ui_kit_text_width(label, 14), th = ui_kit_text_height(label, 14);
    ui_kit_text(label, 14, x + (w - tw) / 2, y + (h - th) / 2 + (pressed ? 1 : 0), UI_RGB(text));
    return ui_kit_clicked(x, y, w, h);
}

static int draw_language(int x, int y, int w) {
    ui_color_t muted = UI_COLOR_TEXT_MUTED;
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
        }
        cx += bw + 10;
    }
    y += 46;
    text_c("More languages can be added from the languages folder.", 13, x, y, &muted);
    y += 22;
    return y;
}

static int draw_scale(int x, int y, int w) {
    ui_color_t muted = UI_COLOR_TEXT_MUTED;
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
    return y + 42;
}

static void draw_mini(int cx, int cy, int w, int h, int theme, int light, int clip_left, int clip_right) {
    ui_color_t base, panel, header, accent;
    int ix = cx + 8, iy = cy + 8, iw = w - 16, side = iw * 32 / 100;
    ui_theme_preview_mode(theme, light, &base, &panel, &header, &accent);
    if (clip_right > clip_left) window_set_clip_rect(clip_left, cy - 2, clip_right - clip_left, h + 4);
    ui_kit_round_box(cx, cy, w, h, 10, UI_RGB(base), UI_RGB(header));
    ui_kit_fill_corners(ix, iy, iw, 12, 4, 1, 1, header.r, header.g, header.b, 255);
    ui_kit_fill_corners(ix + 4, iy + 4, 14, 4, 2, 1, 1, accent.r, accent.g, accent.b, 255);
    ui_kit_fill_corners(ix, iy + 17, side, h - 16 - 17 - 4, 4, 1, 1, panel.r, panel.g, panel.b, 255);
    ui_kit_fill_corners(ix + side + 6, iy + 17, iw - side - 6, 14, 4, 1, 1, panel.r, panel.g, panel.b, 255);
    ui_kit_fill_corners(ix + side + 6, iy + 35, (iw - side - 6) * 60 / 100, 8, 4, 1, 1, accent.r, accent.g, accent.b, 255);
    if (clip_right > clip_left) window_clear_clip_rect();
}

static void draw_frame(int x, int y, int w, int h, int thick, const ui_color_t *c) {
    ui_kit_outline(x, y, w, h, 10, c->r, c->g, c->b);
    if (thick) ui_kit_outline(x + 1, y + 1, w - 2, h - 2, 9, c->r, c->g, c->b);
}

static void draw_badge(int x, int y, int d, const ui_color_t *accent) {
    ui_kit_circle(x, y, d, accent->r, accent->g, accent->b);
    icon_atlas_draw_tinted(ICON_check, x + 4, y + 4, d - 8, 16, 18, 22);
}

static int draw_mode(int x, int y, int w) {
    static const char *labels[3] = {"System", "Light", "Dark"};
    ui_color_t muted = UI_COLOR_TEXT_MUTED;
    int gap = 12, cell_h = 78, label_h = 24;
    int cols = 3, cell_w = (w - gap * 2) / 3;
    int theme = ui_theme_current();
    text_c("Follow the device, or always use light or dark.", 14, x, y, &muted);
    y += 32;
    if (cell_w > 150) cell_w = 150;
    if (cell_w < 70) { cols = 1; cell_w = w; }
    for (int i = 0; i < 3; i++) {
        int col = i % cols, row = i / cols;
        int cx = x + col * (cell_w + gap), cy = y + row * (cell_h + label_h + gap);
        int hover = ui_kit_hover(cx, cy, cell_w, cell_h + label_h);
        int selected = ui_theme_mode() == i;
        float a;
        int lift;
        g_mode_anim[i] = ui_kit_approach(g_mode_anim[i], hover ? 1.0f : 0.0f, 8.0f);
        a = g_mode_anim[i];
        lift = (int)(a * 3.0f + 0.5f);
        cy -= lift;
        if (i == 0) {
            int half = cx + cell_w / 2;
            draw_mini(cx, cy, cell_w, cell_h, theme, 0, 0, 0);
            draw_mini(cx, cy, cell_w, cell_h, theme, 1, half, cx + cell_w + 2);
        } else {
            draw_mini(cx, cy, cell_w, cell_h, theme, i == 1, 0, 0);
        }
        {
            ui_color_t accent = UI_COLOR_ACCENT_BRIGHT;
            ui_color_t border = selected ? accent : ui_kit_blend(UI_COLOR_SURFACE_BORDER, UI_COLOR_SCROLL_THUMB, a);
            if (selected || a > 0.02f) draw_frame(cx, cy, cell_w, cell_h, selected, &border);
            if (selected) draw_badge(cx + cell_w - 26, cy + cell_h - 26, 20, &accent);
        }
        {
            const char *name = tr(labels[i]);
            int tw = ui_kit_text_width(name, 13);
            ui_color_t nc = selected ? UI_COLOR_TEXT_BRIGHT : ui_kit_blend(UI_COLOR_TEXT_MUTED, UI_COLOR_TEXT_BRIGHT, a);
            ui_kit_text(name, 13, cx + (cell_w - tw) / 2, cy + cell_h + 6 + lift, UI_RGB(nc));
        }
        if (ui_kit_clicked(cx, cy, cell_w, cell_h + label_h)) {
            ui_theme_set_mode(i);
            engine_settings_set_mode(ui_theme_mode_id(i));
        }
    }
    y += ((3 + cols - 1) / cols) * (cell_h + label_h + gap) - gap;
    if (ui_theme_mode() == UI_MODE_SYSTEM && system_theme_prefers_dark() < 0) {
        y += 12;
        text_c("This device does not report its mode, so Dark is used.", 13, x, y, &muted);
        y += 20;
    }
    return y + 2;
}

static int draw_colour(int x, int y, int w) {
    ui_color_t muted = UI_COLOR_TEXT_MUTED;
    int count = ui_theme_count(), gap = 12, cols, cell_w, cell_h = 78, label_h = 24;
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
        ui_color_t accent;
        float a;
        int lift;
        ui_theme_preview(i, NULL, NULL, NULL, &accent);
        g_swatch_anim[i] = ui_kit_approach(g_swatch_anim[i], hover ? 1.0f : 0.0f, 8.0f);
        a = g_swatch_anim[i];
        lift = (int)(a * 3.0f + 0.5f);
        cy -= lift;
        draw_mini(cx, cy, cell_w, cell_h, i, ui_theme_is_light(), 0, 0);
        {
            ui_color_t border = selected ? accent : ui_kit_blend(UI_COLOR_SURFACE_BORDER, UI_COLOR_SCROLL_THUMB, a);
            if (selected || a > 0.02f) draw_frame(cx, cy, cell_w, cell_h, selected, &border);
        }
        if (selected) draw_badge(cx + cell_w - 26, cy + cell_h - 26, 20, &accent);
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
    y += ((count + cols - 1) / cols) * (cell_h + label_h + gap) - gap;
    return y + 2;
}

static int draw_viewport_3d(int x, int y, int w) {
    ui_color_t muted = UI_COLOR_TEXT_MUTED;
    ui_color_t bright = UI_COLOR_TEXT_BRIGHT;
    static int s_dirty = 0;
    int slider_w = w - 90 > 160 ? w - 90 : 160;
    if (slider_w > 520) slider_w = 520;
    text_c("How the camera in the 3D view moves and looks.", 14, x, y, &muted);
    y += 30;
    for (int i = 0; i < VIEWPORT_SETTING_COUNT; i++) {
        viewport_setting_t id = (viewport_setting_t)i;
        int value = viewport_setting_get(id);
        char text[24];
        text_c(viewport_setting_label(id), 14, x, y, &bright);
        if (id == VIEWPORT_SETTING_ZOOM_TO_CURSOR) {
            if (choice_button(tr("On"), x + 220, y - 8, 80, value == 1)) { viewport_setting_set(id, 1); viewport_settings_save(); }
            if (choice_button(tr("Off"), x + 310, y - 8, 80, value == 0)) { viewport_setting_set(id, 0); viewport_settings_save(); }
            y += 50;
            continue;
        }
        if (id == VIEWPORT_SETTING_FOV) snprintf(text, sizeof(text), "%d", value);
        else if (id == VIEWPORT_SETTING_NEAR) snprintf(text, sizeof(text), "%d.%02d", value / 100, value % 100);
        else if (id == VIEWPORT_SETTING_FAR) snprintf(text, sizeof(text), "%d", value);
        else snprintf(text, sizeof(text), "%d%%", id == VIEWPORT_SETTING_MOVE_SPEED ? value * 10 : value);
        ui_kit_text(text, 14, x + slider_w + 14, y + 8, UI_RGB(muted));
        {
            int updated = ui_slider(0x5100u + (unsigned)i, x, y + 22, slider_w, value, viewport_setting_min(id), viewport_setting_max(id));
            if (updated != value) { viewport_setting_set(id, updated); s_dirty = 1; }
        }
        y += 62;
    }
    if (s_dirty && !window_mouse_left_down()) {
        viewport_settings_save();
        s_dirty = 0;
    }
    if (choice_button(tr("Reset to defaults"), x, y, 190, 0)) { viewport_settings_reset(); viewport_settings_save(); }
    return y + 44;
}

static int draw_run_window(int x, int y, int w) {
    ui_color_t muted = UI_COLOR_TEXT_MUTED;
    (void)w;
#if defined(__ANDROID__)
    int inside = engine_settings_run_inside_editor();
    text_c("Where the game opens when you run it with the build tools.", 14, x, y, &muted);
    y += 30;
    if (choice_button(tr("Inside the editor"), x, y, 170, inside)) engine_settings_set_run_window("inside");
    if (choice_button(tr("Separate window"), x + 180, y, 170, !inside)) engine_settings_set_run_window("separate");
    y += 42;
    text_c(inside ? "The game appears in the editor window with Stop and Restart buttons." : "The game opens like a separate app.", 13, x, y, &muted);
    y += 20;
    text_c("If it cannot open inside the editor, a separate window is used.", 13, x, y, &muted);
    if (!inside) {
        y += 20;
        text_c("The built-in simulator also fills the screen. Swipe from the right edge to go back to the editor.", 13, x, y, &muted);
    }
    return y + 22;
#else
    text_c("On this device the game opens in its own window.", 14, x, y, &muted);
    return y + 24;
#endif
}

static int draw_packages(int x, int y, int w) {
    ui_color_t muted = UI_COLOR_TEXT_MUTED;
    ui_color_t bright = UI_COLOR_TEXT_PRIMARY;
    text_c("Remove a package to free up storage. You can install it again later.", 14, x, y, &muted);
    y += 34;
    int busy = package_is_busy();
    for (int p = 0; p < PKG_PLATFORM_COUNT; p++) {
        pkg_state_t st = package_platform_state(p);
        ui_kit_rect(x, y, w, ROW_H, 8, UI_RGB(UI_COLOR_SURFACE_RAISED));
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
    return y - 8;
}

static int draw_about(int x, int y, int w) {
    ui_color_t muted = UI_COLOR_TEXT_MUTED;
    (void)w;
    text_c("Copyright (c) 2026 PS2HomeDeveloper", 14, x, y, &muted);
    y += 26;
    text_c("Released under the Mozilla Public License 2.0.", 14, x, y, &muted);
    return y + 22;
}

static int group_matches(const group_t *g, const char *query) {
    if (query[0] == '\0') return 1;
    return ui_text_contains_ci(g->title, query) || ui_text_contains_ci(tr(g->title), query) ||
           ui_text_contains_ci(g->keywords, query) || ui_text_contains_ci(tr(g_categories[g->category]), query);
}

static int draw_group(int index, int x, int y, int w, int show_category) {
    const group_t *g = &g_groups[index];
    int inner_x = x + GROUP_PAD, inner_w = w - GROUP_PAD * 2;
    int start = y, end;
    ui_kit_round_box(x, y, w, g_group_h[index] > 0 ? g_group_h[index] : 60, 12,
                     UI_RGB(UI_COLOR_SURFACE_PANEL), UI_RGB(UI_COLOR_SURFACE_BORDER));
    ui_kit_text(tr(g->title), 17, inner_x, y + 16, UI_RGB(UI_COLOR_TEXT_BRIGHT));
    if (show_category) {
        const char *cat = tr(g_categories[g->category]);
        int cw = ui_kit_text_width(cat, 12);
        ui_kit_text(cat, 12, x + w - GROUP_PAD - cw, y + 19, UI_RGB(UI_COLOR_TEXT_FAINT));
    }
    end = g->draw(inner_x, y + 52, inner_w);
    g_group_h[index] = end - start + GROUP_PAD - 2;
    return start + g_group_h[index] + GROUP_GAP;
}

void settings_page_update_and_draw(int window_w, int window_h) {
    int compact = window_w < 560;
    int searching;
    int cx, cw, view_h, y, end, content_h, max_scroll;
    g_sidebar_w = compact ? SIDEBAR_COMPACT : SIDEBAR_WIDE;
    searching = g_search.text[0] != '\0';
    window_clear(UI_RGB(UI_COLOR_BLACK_MUTED));

    cx = g_sidebar_w + (compact ? 14 : 28);
    cw = window_w - cx - (compact ? 14 : 28);
    if (cw < 160) cw = 160;
    view_h = window_h - TOP_H;
    ui_scrollbar_update(&g_scroll, &g_scroll_drag, g_sidebar_w, window_w - g_sidebar_w, TOP_H, view_h,
                        g_content_h, 40);

    y = TOP_H + 24 - g_scroll;
    end = y;
    if (searching) {
        int shown = 0;
        for (int i = 0; i < GROUP_COUNT; i++) {
            if (!group_matches(&g_groups[i], g_search.text)) continue;
            end = draw_group(i, cx, end, cw, 1);
            shown++;
        }
        if (shown == 0) {
            const char *msg = tr("No settings found");
            ui_kit_text(msg, 15, cx + (cw - ui_kit_text_width(msg, 15)) / 2, y + 40, UI_RGB(UI_COLOR_TEXT_MUTED));
            end = y + 80;
        }
    } else {
        for (int i = 0; i < GROUP_COUNT; i++) {
            if (g_groups[i].category != g_category) continue;
            end = draw_group(i, cx, end, cw, 0);
        }
    }
    content_h = end - (TOP_H - g_scroll) + 8;
    g_content_h = content_h;
    max_scroll = content_h > view_h ? content_h - view_h : 0;
    if (g_scroll > max_scroll) g_scroll = max_scroll;

    ui_scrollbar_draw(g_scroll, g_sidebar_w, window_w - g_sidebar_w, TOP_H, view_h, content_h);
    if (g_fade > 0.0f) {
        g_fade = ui_kit_approach(g_fade, 0.0f, 6.0f);
        window_fill_rect_alpha(g_sidebar_w, TOP_H, window_w - g_sidebar_w, view_h, UI_RGB(UI_COLOR_BLACK_MUTED), (unsigned char)(g_fade * 255.0f));
    }
    window_fill_rect(0, 0, g_sidebar_w, window_h, UI_RGB(UI_COLOR_SURFACE_PANEL));
    window_fill_rect(g_sidebar_w - 1, TOP_H, 1, window_h - TOP_H, UI_RGB(UI_COLOR_SURFACE_BORDER));
    window_fill_rect(0, 0, window_w, TOP_H, UI_RGB(UI_COLOR_SURFACE_RAISED));
    window_fill_rect(0, TOP_H - 1, window_w, 1, UI_RGB(UI_COLOR_SURFACE_BORDER));

    ui_kit_button(tr("Back"), 12, 11, 90, 34, 1, 0);
    if (ui_kit_clicked(12, 11, 90, 34)) g_close = 1;
    {
        int sw = window_w - 102 - 32;
        int sx;
        if (sw > 300) sw = 300;
        if (window_w >= 780) {
            const char *title = tr("Settings");
            ui_kit_text(title, 20, (window_w - ui_kit_text_width(title, 20)) / 2, (TOP_H - 24) / 2, UI_RGB(UI_COLOR_TEXT_BRIGHT));
        }
        sx = window_w - 16 - sw;
        if (sw >= 120) ui_search_box(&g_search, sx, 11, sw, 34, "Search settings", 1);
    }

    {
        static const int icons[CATEGORY_COUNT] = {ICON_settings, ICON_palette, ICON_code, ICON_arrow_right, ICON_storage, ICON_info};
        int base_y = TOP_H + 12;
        float target_y = (float)(base_y + g_category * 46);
        int row_w = g_sidebar_w - 16;
        int cy = base_y;
        if (g_indicator_y < 0.0f) g_indicator_y = target_y;
        {
            float dt = window_get_delta_time();
            if (dt > 0.05f) dt = 0.05f;
            g_indicator_y += (target_y - g_indicator_y) * (dt * 16.0f > 1.0f ? 1.0f : dt * 16.0f);
        }
        if (!searching) ui_kit_round_box(8, (int)(g_indicator_y + 0.5f), row_w, 40, 7, UI_RGB(UI_COLOR_BUTTON_BLUE), UI_RGB(UI_COLOR_BUTTON_BLUE));
        for (int i = 0; i < CATEGORY_COUNT; i++) {
            int sel = !searching && (g_category == i);
            int hover = ui_kit_hover(8, cy, row_w, 40);
            float a = ui_kit_anim_value(0xC0DE0000u + (unsigned)i, hover && !sel);
            ui_color_t ic;
            if (a > 0.01f && !sel) ui_kit_fill_corners(8, cy, row_w, 40, 7, 1, 1, UI_COLOR_SURFACE_CONTROL.r, UI_COLOR_SURFACE_CONTROL.g, UI_COLOR_SURFACE_CONTROL.b, (int)(a * 255.0f));
            ic = sel ? UI_COLOR_ON_ACCENT : ui_kit_blend(UI_COLOR_TEXT_MUTED, UI_COLOR_TEXT_BRIGHT, a);
            icon_atlas_draw_tinted(icons[i], compact ? (g_sidebar_w - 18) / 2 : 20, cy + 11, 18, ic.r, ic.g, ic.b);
            if (!compact) {
                const char *label = tr(g_categories[i]);
                ui_kit_text(label, 15, 48, cy + (40 - ui_kit_text_height(label, 15)) / 2, UI_RGB(ic));
            }
            if (ui_kit_clicked(8, cy, row_w, 40) && (g_category != i || searching)) {
                g_category = i;
                g_scroll = 0;
                g_fade = 1.0f;
                g_search.text[0] = '\0';
                g_search.cursor_pos = 0;
            }
            cy += 46;
        }
    }
}
