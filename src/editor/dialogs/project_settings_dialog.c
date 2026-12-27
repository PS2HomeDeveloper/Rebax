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
#include "editor/dialogs/project_settings_dialog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform/common/window.h"
#include "editor/ui/common.h"
#include "editor/ui/kit.h"
#include "editor/ui/dialog.h"
#include "editor/ui/windows.h"
#include "editor/ui/font.h"
#include "editor/ui/text_field.h"
#include "editor/ui/theme.h"
#include "project/current_project.h"
#include "project/project_file.h"
#include "project/project_main_scene.h"
#include "editor/ui/vector_draw.h"
#include "project/project_types.h"

#define PAGE_DEF_W 760
#define PAGE_DEF_H 520
#define PAGE_W g_page_w
#define PAGE_H g_page_h
static int g_page_w = PAGE_DEF_W, g_page_h = PAGE_DEF_H;
static ui_dialog_drag_t g_drag;
static ui_window_t g_win = UI_WINDOW_INIT(project_settings_dialog_is_open, project_settings_dialog_update, project_settings_dialog_draw);
#define PAD 28
#define SIDEBAR_W 180
#define FIELD_H 32
#define PRESET_H 30
#define PRESET_GAP 8

static int g_open, g_ready, g_section, g_section_count;
typedef struct { char label[48]; int blue; } btn_t;
static btn_t g_save_btn, g_cancel_btn;
static void btn_make(btn_t *btn, const char *label, int blue) { snprintf(btn->label, sizeof(btn->label), "%s", label); btn->blue = blue; }
static void btn_free(btn_t *btn) { memset(btn, 0, sizeof(*btn)); }
static int btn_w(const btn_t *btn) { return ui_kit_button_width(btn->label); }
static void btn_draw(const btn_t *btn, int x, int y) { ui_kit_button(btn->label, x, y, btn_w(btn), UI_KIT_BUTTON_H, 1, btn->blue); }
#define BTN_GAP 10
#define AUTOSAVE_Y 268
#define MAIN_SCENE_Y 384
#define MAIN_SCENE_W 260
#define SCENE_POPUP_ROWS 7
#define SCENE_ITEM_H 30
static char g_scene_names[PROJECT_MAIN_SCENE_LIST_MAX][PROJECT_SCENE_NAME_MAX];
static int g_scene_count, g_scene_popup, g_scene_scroll;
static char g_main_scene[PROJECT_SCENE_NAME_MAX], g_main_display[PROJECT_SCENE_NAME_MAX];
static text_field_t g_name, g_game, g_width, g_height, g_as_field;
static int g_as_on = 1, g_as_unit = 1;
static const int g_unit_mult[3] = {1, 60, 3600};
static const char *g_unit_label[3] = {"Seconds", "Minutes", "Hours"};
static window_texture_t *g_title, *g_general, *g_display, *g_video, *g_input, *g_audio, *g_platforms;
static int g_tw, g_th, g_gw, g_gh, g_dw, g_dh, g_vw, g_vh, g_iw, g_ih, g_aw, g_ah, g_pw, g_ph;
static const char *g_sections[5];
static int g_section_ready[5];
static const int g_preset_w[] = {320, 640, 800, 1280, 1920};
static const int g_preset_h[] = {240, 448, 600, 720, 1080};

static window_texture_t *make(const char *s, int size, int *w, int *h) {
    return ui_make_text_texture(s, FONT_WEIGHT_REGULAR, size, w, h);
}
static void set_field(text_field_t *f, int value) {
    snprintf(f->text, sizeof(f->text), "%d", value);
    f->cursor_pos = (int)strlen(f->text); f->scroll_offset = 0;
}
static int field_value(const text_field_t *f, int fallback) {
    int v = atoi(f->text); return v > 0 && v <= 16384 ? v : fallback;
}
static void refresh_sections(void) {
    const project_settings_t *s = current_project_get_settings();
    g_section_count = 0;
    if (s == NULL || s->type == PROJECT_TYPE_MODERN) {
        g_sections[0] = "General"; g_sections[1] = "Display"; g_sections[2] = "Input"; g_sections[3] = "Audio"; g_sections[4] = "Platforms";
        g_section_count = 5; g_section_ready[0] = g_section_ready[1] = 1; g_section_ready[2] = g_section_ready[3] = g_section_ready[4] = 0;
    } else {
        g_sections[0] = "General"; g_sections[1] = "Video"; g_sections[2] = "Audio";
        g_section_count = 3; g_section_ready[0] = g_section_ready[1] = 1; g_section_ready[2] = 0;
    }
}
static void refresh_fields(void) {
    const project_settings_t *s = current_project_get_settings();
    if (s == NULL) return;
    snprintf(g_name.text, sizeof(g_name.text), "%s", s->name);
    g_name.cursor_pos = (int)strlen(g_name.text);
    snprintf(g_game.text, sizeof(g_game.text), "%s", s->game_name[0] ? s->game_name : s->name);
    g_game.cursor_pos = (int)strlen(g_game.text);
    g_game.scroll_offset = 0;
    set_field(&g_width, s->display_width); set_field(&g_height, s->display_height);
    snprintf(g_main_scene, sizeof(g_main_scene), "%s", s->main_scene);
    g_scene_count = project_main_scene_list(g_scene_names, PROJECT_MAIN_SCENE_LIST_MAX);
    project_main_scene_effective(g_main_display, sizeof(g_main_display));
    g_scene_popup = 0;
    g_scene_scroll = 0;
    g_as_on = s->autosave_seconds > 0;
    {
        int secs = g_as_on ? s->autosave_seconds : 120;
        g_as_unit = secs % 3600 == 0 ? 2 : (secs % 60 == 0 ? 1 : 0);
        set_field(&g_as_field, secs / g_unit_mult[g_as_unit]);
    }
}
static unsigned g_theme_seen;

static void ensure_ready(void) {
    if (ui_dialog_is_current(&g_ready, &g_theme_seen, project_settings_dialog_shutdown)) return;
    text_field_init(&g_name); text_field_init(&g_game); text_field_init(&g_width); text_field_init(&g_height); text_field_init(&g_as_field);
    g_title = make("Project Settings", 20, &g_tw, &g_th);
    g_general = make("General", 15, &g_gw, &g_gh); g_display = make("Display", 15, &g_dw, &g_dh); g_video = make("Video", 15, &g_vw, &g_vh);
    g_input = make("Input", 15, &g_iw, &g_ih); g_audio = make("Audio", 15, &g_aw, &g_ah);
    g_platforms = make("Platforms", 15, &g_pw, &g_ph);
    btn_make(&g_save_btn, "Save", 1); btn_make(&g_cancel_btn, "Cancel", 0);
}
void project_settings_dialog_open(void) { ui_dialog_drag_reset(&g_drag); ensure_ready(); refresh_sections(); refresh_fields(); g_section = 0; g_open = current_project_is_open(); if (g_open) ui_windows_show(&g_win); }
int project_settings_dialog_is_open(void) { return g_open; }
static void close_dialog(void) {
    g_open = 0; g_name.focused = g_game.focused = g_width.focused = g_height.focused = g_as_field.focused = 0; window_stop_text_input();
}
static void save_settings(void) {
    const project_settings_t *old = current_project_get_settings();
    const char *root = current_project_get_path();
    if (old == NULL || root == NULL) return;
    project_settings_t s = *old;
    snprintf(s.name, sizeof(s.name), "%s", (g_name.text[0] && project_name_error(g_name.text) == NULL) ? g_name.text : old->name);
    snprintf(s.game_name, sizeof(s.game_name), "%s", (g_game.text[0] && project_name_error(g_game.text) == NULL) ? g_game.text : old->game_name);
    if (current_project_is_modern()) {
        s.display_width = field_value(&g_width, old->display_width);
        s.display_height = field_value(&g_height, old->display_height);
    }
    snprintf(s.main_scene, sizeof(s.main_scene), "%s", g_main_scene);
    if (g_as_on) {
        long total = (long)atoi(g_as_field.text) * g_unit_mult[g_as_unit];
        if (total < 10) total = 10;
        if (total > 86400) total = 86400;
        s.autosave_seconds = (int)total;
    } else s.autosave_seconds = 0;
    if (project_file_save(root, &s)) current_project_set(root, &s);
    close_dialog();
}
void project_settings_dialog_update(int window_w, int window_h) {
    (void)window_w; (void)window_h;
    if (!g_open) return;
    int dx, dy; { ui_dialog_place(&g_drag, 1, window_w, window_h, PAGE_DEF_W, PAGE_DEF_H, PAGE_DEF_W, PAGE_DEF_H, 44, 1, &dx, &dy, &g_page_w, &g_page_h); }
    int content_x = dx + SIDEBAR_W + PAD + 16, content_w = PAGE_W - SIDEBAR_W - PAD * 2 - 16;
    if (g_section == 0 && g_scene_popup) {
        int rows = g_scene_count < SCENE_POPUP_ROWS ? g_scene_count : SCENE_POPUP_ROWS;
        int px = content_x, py = dy + MAIN_SCENE_Y + 52 - rows * SCENE_ITEM_H - 8;
        int mx = window_mouse_x(), my = window_mouse_y();
        int wheel = window_mouse_wheel_delta();
        if (wheel != 0 && ui_point_in_rect(mx, my, px, py, MAIN_SCENE_W, rows * SCENE_ITEM_H)) {
            g_scene_scroll -= wheel > 0 ? 1 : -1;
            if (g_scene_scroll > g_scene_count - rows) g_scene_scroll = g_scene_count - rows;
            if (g_scene_scroll < 0) g_scene_scroll = 0;
        }
        if (window_mouse_left_just_pressed()) {
            if (ui_point_in_rect(mx, my, px, py, MAIN_SCENE_W, rows * SCENE_ITEM_H)) {
                int item = g_scene_scroll + (my - py) / SCENE_ITEM_H;
                if (item >= 0 && item < g_scene_count) {
                    snprintf(g_main_scene, sizeof(g_main_scene), "%s", g_scene_names[item]);
                    snprintf(g_main_display, sizeof(g_main_display), "%s", g_scene_names[item]);
                }
            }
            g_scene_popup = 0;
        }
        return;
    }
    if (window_mouse_left_just_pressed()) {
        int mx = window_mouse_x(), my = window_mouse_y();
        if (ui_dialog_close_button_hit(mx, my, dx + PAGE_W - PAD - 22, dy + 11, 22)) { close_dialog(); return; }
        if (g_section == 0 && g_scene_count > 0 && ui_point_in_rect(mx, my, content_x, dy + MAIN_SCENE_Y + 52, MAIN_SCENE_W, FIELD_H)) { g_scene_popup = 1; return; }
        for (int i = 0; i < g_section_count; i++) if (ui_point_in_rect(mx, my, dx + 12, dy + 76 + i * 48, SIDEBAR_W - 24, 38)) { if (g_section_ready[i]) g_section = i; }
        if (g_section == 0) {
            int row = dy + AUTOSAVE_Y + 52;
            if (ui_point_in_rect(mx, my, content_x, row, 88, FIELD_H)) g_as_on = 0;
            if (ui_point_in_rect(mx, my, content_x + 96, row, 88, FIELD_H)) g_as_on = 1;
            if (g_as_on) for (int i = 0; i < 3; i++)
                if (ui_point_in_rect(mx, my, content_x + 312 + i * 66, row, 62, FIELD_H)) g_as_unit = i;
        }
        if (g_section == 1 && current_project_is_modern()) {
            for (int i = 0; i < 5; i++) {
                int x = content_x + (i % 3) * 150, y = dy + 208 + (i / 3) * 38;
                if (ui_point_in_rect(mx, my, x, y, 140, PRESET_H)) { set_field(&g_width, g_preset_w[i]); set_field(&g_height, g_preset_h[i]); }
            }
        }
        int by = dy + PAGE_H - PAD - UI_KIT_BUTTON_H;
        int cancel_x = dx + PAGE_W - PAD - btn_w(&g_cancel_btn);
        int save_x = cancel_x - BTN_GAP - btn_w(&g_save_btn);
        if (ui_point_in_rect(mx, my, save_x, by, btn_w(&g_save_btn), UI_KIT_BUTTON_H)) { save_settings(); return; }
        if (ui_point_in_rect(mx, my, cancel_x, by, btn_w(&g_cancel_btn), UI_KIT_BUTTON_H)) { close_dialog(); return; }
    }
    if (g_section == 0) {
        text_field_update(&g_name, content_x, dy + 142, content_w, FIELD_H, content_w);
        text_field_update(&g_game, content_x, dy + 218, content_w, FIELD_H, content_w);
        if (g_as_on) {
            text_field_update(&g_as_field, content_x + 208, dy + AUTOSAVE_Y + 52, 96, FIELD_H, 96);
            int n = 0;
            for (const char *p = g_as_field.text; *p; p++) if (*p >= '0' && *p <= '9' && n < 5) g_as_field.text[n++] = *p;
            g_as_field.text[n] = '\0';
            if (g_as_field.cursor_pos > n) g_as_field.cursor_pos = n;
        } else g_as_field.focused = 0;
    }
    if (g_section == 1 && current_project_is_modern()) {
        text_field_update(&g_width, content_x, dy + 142, 150, FIELD_H, 150);
        text_field_update(&g_height, content_x + 178, dy + 142, 150, FIELD_H, 150);
    }
    if (g_name.focused || g_game.focused || g_width.focused || g_height.focused || g_as_field.focused) window_start_text_input(); else window_stop_text_input();
}
static void draw_text(window_texture_t *t, int x, int y, int w, int h, ui_color_t c) { if (t) window_draw_texture_tinted(t, x, y, w, h, UI_RGB(c)); }
static void draw_label(const char *s, int x, int y) { ui_kit_text(s, 13, x, y, UI_RGB(UI_COLOR_TEXT_MUTED)); }
static void draw_chip(const char *label, int x, int y, int w, int h, int selected) {
    int hot = !selected && ui_kit_hover(x, y, w, h);
    ui_color_t c = selected ? UI_COLOR_BUTTON_BLUE : (hot ? ui_kit_blend(UI_COLOR_SURFACE_CONTROL, UI_COLOR_SURFACE_BORDER, 0.7f) : UI_COLOR_SURFACE_CONTROL);
    char fit[48];
    ui_kit_rect(x, y, w, h, 6, c.r, c.g, c.b);
    ui_kit_fit_text(label, 13, w - 8, fit, (int)sizeof(fit));
    ui_kit_text(fit, 13, x + (w - ui_kit_text_width(fit, 13)) / 2, y + (h - ui_kit_text_height(fit, 13)) / 2, UI_RGB(selected ? UI_COLOR_ON_ACCENT : UI_COLOR_TEXT_BRIGHT));
}
void project_settings_dialog_draw(int window_w, int window_h) {
    if (!g_open) return;
    int dx, dy; ui_dialog_draw_backdrop(window_w, window_h); { ui_dialog_place(&g_drag, 0, window_w, window_h, PAGE_DEF_W, PAGE_DEF_H, PAGE_DEF_W, PAGE_DEF_H, 44, 1, &dx, &dy, &g_page_w, &g_page_h); }
    ui_dialog_draw_frame(dx, dy, PAGE_W, PAGE_H); ui_dialog_draw_title_left(g_title, g_tw, g_th, dx + PAD, dy, 44, PAD);
    window_fill_rect(dx, dy + 44, SIDEBAR_W, PAGE_H - 44, UI_COLOR_BLACK_MUTED.r, UI_COLOR_BLACK_MUTED.g, UI_COLOR_BLACK_MUTED.b);
    for (int i = 0; i < g_section_count; i++) {
        int y = dy + 76 + i * 48, active = i == g_section;
        {
            int hot = !active && g_section_ready[i] && ui_kit_hover(dx + 12, y, SIDEBAR_W - 24, 38);
            ui_color_t bg = active ? UI_COLOR_BUTTON_BLUE : (hot ? UI_COLOR_SURFACE_PANEL : UI_COLOR_BLACK_MUTED);
            ui_kit_rect(dx + 12, y, SIDEBAR_W - 24, 38, 8, bg.r, bg.g, bg.b);
        }
        int w = 0, h = 0; window_texture_t *t = i == 0 ? g_general : i == 1 ? (current_project_is_modern() ? g_display : g_video) : i == 2 ? (current_project_is_modern() ? g_input : g_audio) : i == 3 ? g_audio : g_platforms;
        if (i == 0) { w = g_gw; h = g_gh; } else if (i == 1) { w = current_project_is_modern() ? g_dw : g_vw; h = current_project_is_modern() ? g_dh : g_vh; } else if (i == 2) { w = current_project_is_modern() ? g_iw : g_aw; h = current_project_is_modern() ? g_ih : g_ah; } else if (i == 3) { w = g_aw; h = g_ah; } else { w = g_pw; h = g_ph; }
        draw_text(t, dx + 24, y + (38 - h) / 2, w, h, active ? UI_COLOR_ON_ACCENT : (g_section_ready[i] ? UI_COLOR_TEXT_BRIGHT : UI_COLOR_TEXT_DISABLED));
        if (!g_section_ready[i]) draw_label("Soon", dx + SIDEBAR_W - 52, y + 12);
    }
    int x = dx + SIDEBAR_W + PAD + 16, w = PAGE_W - SIDEBAR_W - PAD * 2 - 16;
    if (g_section == 0) {
        draw_label("Project name", x, dy + 112); text_field_draw(&g_name, x, dy + 142, w, FIELD_H, 16);
        draw_label("Game name (shown on the game window and used for the exported file)", x, dy + 188); text_field_draw(&g_game, x, dy + 218, w, FIELD_H, 16);
        {
            int row = dy + AUTOSAVE_Y + 52;
            ui_kit_text("Autosave", 15, x, dy + AUTOSAVE_Y, UI_RGB(UI_COLOR_TEXT_PRIMARY));
            draw_label("Saves open scenes and scripts automatically.", x, dy + AUTOSAVE_Y + 24);
            draw_chip("Off", x, row, 88, FIELD_H, !g_as_on);
            draw_chip("On", x + 96, row, 88, FIELD_H, g_as_on);
            if (g_as_on) {
                text_field_draw(&g_as_field, x + 208, row, 96, FIELD_H, 16);
                for (int i = 0; i < 3; i++) draw_chip(g_unit_label[i], x + 312 + i * 66, row, 62, FIELD_H, g_as_unit == i);
                if ((long)atoi(g_as_field.text) * g_unit_mult[g_as_unit] < 10)
                    ui_kit_text("Minimum is 10 seconds.", 13, x, row + FIELD_H + 8, UI_RGB(UI_COLOR_WARNING));
            }
        }
        {
            int row = dy + MAIN_SCENE_Y + 52;
            int hot = ui_kit_hover(x, row, MAIN_SCENE_W, FIELD_H) && !g_scene_popup;
            ui_color_t fill = hot ? UI_COLOR_SURFACE_BORDER : UI_COLOR_SURFACE_CONTROL;
            char fit[PROJECT_SCENE_NAME_MAX];
            ui_kit_text("Main scene", 15, x, dy + MAIN_SCENE_Y, UI_RGB(UI_COLOR_TEXT_PRIMARY));
            draw_label("The scene that starts first when the game runs.", x, dy + MAIN_SCENE_Y + 24);
            ui_kit_rect(x, row, MAIN_SCENE_W, FIELD_H, 6, fill.r, fill.g, fill.b);
            ui_kit_fit_text(g_scene_count > 0 ? g_main_display : "No scenes", 13, MAIN_SCENE_W - 44, fit, (int)sizeof(fit));
            ui_kit_text(fit, 13, x + 12, row + (FIELD_H - ui_kit_text_height(fit, 13)) / 2, UI_RGB(UI_COLOR_TEXT_BRIGHT));
            vd_begin();
            vd_triangle((float)(x + MAIN_SCENE_W - 22), (float)(row + FIELD_H / 2 - 3), (float)(x + MAIN_SCENE_W - 12), (float)(row + FIELD_H / 2 - 3), (float)(x + MAIN_SCENE_W - 17), (float)(row + FIELD_H / 2 + 4),
                        UI_RGB(UI_COLOR_TEXT_MUTED), 1.0f);
            vd_end();
            if (g_scene_popup) {
                int rows = g_scene_count < SCENE_POPUP_ROWS ? g_scene_count : SCENE_POPUP_ROWS;
                int py = row - rows * SCENE_ITEM_H - 8;
                ui_kit_rect(x, py - 4, MAIN_SCENE_W, rows * SCENE_ITEM_H + 8, 6, UI_RGB(UI_COLOR_SURFACE_RAISED));
                ui_kit_outline(x, py - 4, MAIN_SCENE_W, rows * SCENE_ITEM_H + 8, 6, UI_RGB(UI_COLOR_BORDER_STRONG));
                for (int i = 0; i < rows; i++) {
                    int item = g_scene_scroll + i;
                    int iy = py + i * SCENE_ITEM_H;
                    if (item >= g_scene_count) break;
                    if (ui_kit_hover(x + 4, iy, MAIN_SCENE_W - 8, SCENE_ITEM_H)) ui_kit_rect(x + 4, iy, MAIN_SCENE_W - 8, SCENE_ITEM_H, 4, UI_RGB(UI_COLOR_HOVER_BLUE));
                    if (strcmp(g_scene_names[item], g_main_display) == 0) ui_kit_rect(x + 4, iy + 6, 3, SCENE_ITEM_H - 12, 1, UI_RGB(UI_COLOR_ACCENT_BRIGHT));
                    ui_kit_fit_text(g_scene_names[item], 13, MAIN_SCENE_W - 32, fit, (int)sizeof(fit));
                    ui_kit_text(fit, 13, x + 16, iy + (SCENE_ITEM_H - ui_kit_text_height(fit, 13)) / 2, UI_RGB(UI_COLOR_TEXT_PRIMARY));
                }
            }
        }
    } else if (g_section == 1 && !current_project_is_modern()) {
        const project_settings_t *ps = current_project_get_settings();
        draw_label(ps != NULL && ps->type == PROJECT_TYPE_PS2 ? "PlayStation 2 projects use the console video mode." : "PlayStation 1 projects use the console video modes.", x, dy + 112);
        draw_label("Resolution is not configured for this project type.", x, dy + 144);
    } else if (g_section == 1) {
        draw_label("Width", x, dy + 112); draw_label("Height", x + 178, dy + 112);
        text_field_draw(&g_width, x, dy + 142, 150, FIELD_H, 16); text_field_draw(&g_height, x + 178, dy + 142, 150, FIELD_H, 16);
        draw_label("Presets", x, dy + 190);
        for (int i = 0; i < 5; i++) { int px = x + (i % 3) * 150, py = dy + 208 + (i / 3) * 38; char label[32]; snprintf(label, sizeof(label), "%d x %d", g_preset_w[i], g_preset_h[i]); draw_chip(label, px, py, 140, PRESET_H, g_preset_w[i] == field_value(&g_width, 0) && g_preset_h[i] == field_value(&g_height, 0)); }
        int cw = field_value(&g_width, 640), ch = field_value(&g_height, 448); draw_label(cw >= ch ? "Orientation: Landscape" : "Orientation: Portrait", x, dy + 306);
        draw_label("Custom values are saved with the project.", x, dy + 344);
    } else { draw_label("This section is planned for a future release.", x, dy + 120); }
    int by = dy + PAGE_H - PAD - UI_KIT_BUTTON_H;
    int cancel_x = dx + PAGE_W - PAD - btn_w(&g_cancel_btn);
    btn_draw(&g_cancel_btn, cancel_x, by);
    btn_draw(&g_save_btn, cancel_x - BTN_GAP - btn_w(&g_save_btn), by);
}
void project_settings_dialog_shutdown(void) { btn_free(&g_save_btn); btn_free(&g_cancel_btn); text_field_free(&g_name); text_field_free(&g_game); text_field_free(&g_width); text_field_free(&g_height); text_field_free(&g_as_field); if (g_title) window_destroy_texture(g_title); if (g_general) window_destroy_texture(g_general); if (g_display) window_destroy_texture(g_display); if (g_video) window_destroy_texture(g_video); if (g_input) window_destroy_texture(g_input); if (g_audio) window_destroy_texture(g_audio); if (g_platforms) window_destroy_texture(g_platforms); memset(&g_name, 0, sizeof(g_name)); memset(&g_game, 0, sizeof(g_game)); memset(&g_as_field, 0, sizeof(g_as_field)); g_title = g_general = g_display = g_video = g_input = g_audio = g_platforms = NULL; g_open = g_ready = 0; }
