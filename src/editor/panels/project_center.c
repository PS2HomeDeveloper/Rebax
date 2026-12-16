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

#include "core/i18n.h"
#include "editor/ui/theme.h"
#include "editor/panels/settings_page.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "editor/panels/project_center.h"
#include "editor/ui/windows.h"
#include "platform/common/window.h"
#include "editor/ui/font.h"
#include "editor/ui/base.h"
#include "editor/ui/draw_kit.h"
#include "editor/ui/icon_atlas.h"
#include "editor/ui/text_field.h"
#include "editor/dialogs/project.h"
#include "editor/dialogs/packages.h"
#include "project/project_catalog.h"
#include "editor/panels/file_manager.h"
#include "project/current_project.h"
#include "project/project_file.h"
#include "editor/core/project_session.h"
#include "core/app_state.h"
#include "editor/panels/scene_tabs.h"
#include "scene/scene_data.h"
#include "scene/current_scene.h"

#define ROW_HEIGHT 64
#define LIST_PADDING 18
#define BUTTON_COUNT 5
#define ACTION_H 40
#define ACTION_GAP 10

typedef struct {
    char path[PROJECT_CATALOG_PATH_MAX];
    char name[PROJECT_CATALOG_NAME_MAX];
    window_texture_t *name_tex;
    window_texture_t *path_tex;
    window_texture_t *date_tex;
    window_texture_t *letter_tex;
    int name_w, name_h, path_w, path_h, date_w, date_h, letter_w, letter_h;
    int name_fit, path_fit;
} project_visual_t;

static const char *g_button_labels[BUTTON_COUNT] = {
    "Create Project", "Import Project", "Remove from List", "Export Packages", "Settings"
};
static const int g_button_icons[BUTTON_COUNT] = { ICON_add, ICON_folder_add, ICON_minus, ICON_storage, ICON_settings };
static project_visual_t g_visuals[PROJECT_CATALOG_MAX];
static int g_filtered[PROJECT_CATALOG_MAX];
static int g_filtered_count;
static char g_filter_applied[TEXT_FIELD_MAX_LEN];
static text_field_t g_filter;
static int g_visual_count = -1;
static int g_filter_input;
static int g_ready;
static int g_selected = -1;
static int g_scroll_first;
static int g_last_clicked_project = -1;
static int g_press_project = -1;
static int g_press_y;
static int g_press_first;
static int g_press_moved;
static float g_clock_seconds;
static float g_last_project_click_seconds = -1.0f;
static float g_intro;
static char g_selected_path[PROJECT_CATALOG_PATH_MAX];
static char g_notice[180];
static float g_notice_time;
static window_texture_t *g_title_tex;
static window_texture_t *g_subtitle_tex;
static window_texture_t *g_brand_tex;
static window_texture_t *g_logo_tex;
static window_texture_t *g_empty_tex;
static window_texture_t *g_notice_tex;
static int g_notice_w, g_notice_h;
static int g_empty_w, g_empty_h;
static int g_title_w, g_title_h, g_subtitle_w, g_subtitle_h, g_brand_w, g_brand_h, g_logo_w, g_logo_h;

void ui_project_center_layout(int window_w, int window_h,
                               ui_rect_t *out_searchbar,
                               ui_rect_t *out_project_panel,
                               ui_rect_t *out_buttons_panel) {
    if (!out_searchbar || !out_project_panel || !out_buttons_panel) return;
    out_searchbar->x = 0; out_searchbar->y = 0;
    out_searchbar->w = window_w; out_searchbar->h = UI_SEARCHBAR_HEIGHT;
    out_project_panel->x = 16; out_project_panel->y = UI_SEARCHBAR_HEIGHT + 12;
    out_project_panel->w = window_w - UI_RIGHT_PANEL_WIDTH - UI_PANEL_GAP - 24;
    out_project_panel->h = window_h - UI_SEARCHBAR_HEIGHT - 28;
    out_buttons_panel->x = window_w - UI_RIGHT_PANEL_WIDTH - 12;
    out_buttons_panel->y = UI_SEARCHBAR_HEIGHT + 12;
    out_buttons_panel->w = UI_RIGHT_PANEL_WIDTH;
    out_buttons_panel->h = window_h - UI_SEARCHBAR_HEIGHT - 28;
}

static void set_notice(const char *message) {
    snprintf(g_notice, sizeof(g_notice), "%s", message ? message : "");
    g_notice_time = 4.0f;
    if (g_notice_tex) window_destroy_texture(g_notice_tex);
    g_notice_tex = ui_make_text_texture(tr(g_notice), FONT_WEIGHT_REGULAR, 12, &g_notice_w, &g_notice_h);
}

static void destroy_visuals(void) {
    for (int i = 0; i < PROJECT_CATALOG_MAX; i++) {
        if (g_visuals[i].name_tex) window_destroy_texture(g_visuals[i].name_tex);
        if (g_visuals[i].path_tex) window_destroy_texture(g_visuals[i].path_tex);
        if (g_visuals[i].date_tex) window_destroy_texture(g_visuals[i].date_tex);
        if (g_visuals[i].letter_tex) window_destroy_texture(g_visuals[i].letter_tex);
        memset(&g_visuals[i], 0, sizeof(g_visuals[i]));
    }
    g_visual_count = -1;
}

static void ensure_ready(void) {
    if (g_ready) return;
    g_ready = 1;
    font_init();
    project_catalog_load();
    text_field_init(&g_filter);
    g_filter_applied[0] = '\0';
    g_intro = 0.0f;
    g_title_tex = ui_make_text_texture(tr("Projects"), FONT_WEIGHT_BOLD, 18, &g_title_w, &g_title_h);
    g_subtitle_tex = ui_make_text_texture(tr("Open a recent project or add an existing Rebax project."),
                                          FONT_WEIGHT_REGULAR, 12, &g_subtitle_w, &g_subtitle_h);
    g_empty_tex = ui_make_text_texture(tr("No recent projects. Create or import one to begin."),
                                       FONT_WEIGHT_REGULAR, 12, &g_empty_w, &g_empty_h);
    g_brand_tex = ui_make_text_texture("Rebax", FONT_WEIGHT_BOLD, 20, &g_brand_w, &g_brand_h);
    g_logo_tex = ui_make_text_texture("R", FONT_WEIGHT_BOLD, 20, &g_logo_w, &g_logo_h);
}

static int contains_nocase(const char *text, const char *needle) {
    size_t n = strlen(needle);
    if (n == 0) return 1;
    for (; *text; text++) {
        size_t i = 0;
        while (i < n && text[i] && tolower((unsigned char)text[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == n) return 1;
    }
    return 0;
}

static void apply_filter(void) {
    int count = project_catalog_count();
    g_filtered_count = 0;
    for (int i = 0; i < count && i < PROJECT_CATALOG_MAX; i++) {
        const project_catalog_entry_t *entry = project_catalog_get(i);
        if (!entry) continue;
        if (contains_nocase(entry->name, g_filter.text) || contains_nocase(entry->path, g_filter.text)) g_filtered[g_filtered_count++] = i;
    }
    snprintf(g_filter_applied, sizeof(g_filter_applied), "%s", g_filter.text);
}

static void build_visuals(void) {
    ensure_ready();
    int count = project_catalog_count();
    int changed = (count != g_visual_count);
    if (!changed) {
        for (int i = 0; i < count; i++) {
            const project_catalog_entry_t *entry = project_catalog_get(i);
            if (!entry || strcmp(entry->path, g_visuals[i].path) != 0 ||
                strcmp(entry->name, g_visuals[i].name) != 0) { changed = 1; break; }
        }
    }
    if (!changed) {
        if (strcmp(g_filter_applied, g_filter.text) != 0) apply_filter();
        return;
    }
    destroy_visuals();
    count = project_catalog_count();
    for (int i = 0; i < count; i++) {
        const project_catalog_entry_t *entry = project_catalog_get(i);
        if (!entry) continue;
        project_visual_t *v = &g_visuals[i];
        snprintf(v->path, sizeof(v->path), "%s", entry->path);
        snprintf(v->name, sizeof(v->name), "%s", entry->name);
        char date[64];
        snprintf(date, sizeof(date), "%s", tr("Last opened: unknown"));
        if (entry->last_opened > 0) {
            time_t t = (time_t)entry->last_opened;
            struct tm *tmv = localtime(&t);
            if (tmv) strftime(date, sizeof(date), tr("Last opened: %Y-%m-%d %H:%M"), tmv);
        }
        v->date_tex = ui_make_text_texture(date, FONT_WEIGHT_REGULAR, 10, &v->date_w, &v->date_h);
        {
            char letter[8] = "?";
            const unsigned char *p = (const unsigned char *)v->name;
            if (p[0]) {
                int n = 1;
                if (p[0] >= 0xF0) n = 4; else if (p[0] >= 0xE0) n = 3; else if (p[0] >= 0xC0) n = 2;
                memcpy(letter, v->name, (size_t)n);
                letter[n] = '\0';
                if (n == 1) letter[0] = (char)toupper(p[0]);
            }
            v->letter_tex = ui_make_text_texture(letter, FONT_WEIGHT_BOLD, 20, &v->letter_w, &v->letter_h);
        }
    }
    g_visual_count = count;
    if (g_selected_path[0]) {
        g_selected = -1;
        for (int i = 0; i < count; i++) if (strcmp(g_visuals[i].path, g_selected_path) == 0) g_selected = i;
    }
    apply_filter();
}

static void open_selected_project(void);

static void on_import_project(const char *path, void *user_data) {
    (void)user_data;
    if (!path) return;
    char error[160];
    project_settings_t settings;
    if (!project_file_load(path, &settings, error, sizeof(error))) {
        set_notice(error);
        return;
    }
    if (project_catalog_add(path)) {
        snprintf(g_selected_path, sizeof(g_selected_path), "%s", path);
        build_visuals();
        set_notice("Project added to the list.");
    } else set_notice("Could not save the project list in the Editor folder.");
}

static void open_selected_project(void) {
    const project_catalog_entry_t *entry = project_catalog_get(g_selected);
    if (!entry) { set_notice("Select a project first."); return; }
    char path[PROJECT_CATALOG_PATH_MAX], error[160];
    snprintf(path, sizeof(path), "%s", entry->path);
    if (!project_session_open(path, error, sizeof(error))) {
        set_notice(error);
        if (!project_catalog_is_valid(path)) {
            project_catalog_remove(g_selected);
            g_selected = -1;
            g_selected_path[0] = '\0';
        }
        return;
    }
    app_state_set_screen(APP_SCREEN_EDITOR);
}

static int filtered_position(int catalog_index) {
    for (int i = 0; i < g_filtered_count; i++) if (g_filtered[i] == catalog_index) return i;
    return -1;
}

static ui_rect_t card_rect(const ui_rect_t *r) { return *r; }

static void draw_card(const ui_rect_t *r) {
    ui_rect_t c = card_rect(r);
    ui_kit_round_box(c.x, c.y, c.w, c.h, 12, UI_RGB(UI_COLOR_SURFACE_PANEL), UI_RGB(UI_COLOR_SURFACE_BORDER));
}

static int action_button(int index, int x, int y, int w, int enabled, int primary) {
    int hover = enabled && ui_kit_hover(x, y, w, ACTION_H);
    int pressed = hover && window_mouse_left_down();
    float a = ui_kit_anim_value(0xAC710000u + (unsigned)index, hover);
    ui_color_t fill, border, content;
    int icon_x, text_x, ty;
    const char *label = tr(g_button_labels[index]);
    if (!enabled) {
        fill = UI_COLOR_SURFACE_PANEL; border = UI_COLOR_SURFACE_RAISED; content = UI_COLOR_TEXT_DISABLED;
    } else if (primary) {
        ui_color_t lit = ui_kit_blend(UI_COLOR_BUTTON_BLUE, UI_COLOR_ACCENT_BRIGHT, 0.45f);
        fill = pressed ? UI_COLOR_HOVER_BLUE : ui_kit_blend(UI_COLOR_BUTTON_BLUE, lit, a);
        border = ui_kit_blend(UI_COLOR_HOVER_BLUE, UI_COLOR_ACCENT_BRIGHT, a);
        content = UI_COLOR_TEXT_BRIGHT;
    } else {
        fill = pressed ? UI_COLOR_SURFACE_RAISED : ui_kit_blend(UI_COLOR_SURFACE_CONTROL, UI_COLOR_SURFACE_BORDER, a);
        border = ui_kit_blend(UI_COLOR_BORDER_STRONG, UI_COLOR_SCROLL_THUMB, a);
        content = ui_kit_blend(UI_COLOR_TEXT_PRIMARY, UI_COLOR_TEXT_BRIGHT, a);
    }
    ui_kit_round_box(x, y, w, ACTION_H, 8, UI_RGB(fill), UI_RGB(border));
    icon_x = x + 14 + (hover && !pressed ? 1 : 0);
    text_x = icon_x + 18 + 12;
    ty = y + (ACTION_H - ui_kit_text_height(label, 14)) / 2 + (pressed ? 1 : 0);
    icon_atlas_draw_tinted(g_button_icons[index], icon_x, y + (ACTION_H - 18) / 2 + (pressed ? 1 : 0), 18, content.r, content.g, content.b);
    ui_kit_text(label, 14, text_x, ty, UI_RGB(content));
    if (hover) window_set_cursor(4);
    return hover && window_mouse_left_just_pressed();
}

void ui_project_center_draw(int window_w, int window_h) {
    ensure_ready();
    float dt = window_get_delta_time();
    if (dt > 0.05f) dt = 0.05f;
    g_clock_seconds += dt;
    g_intro = ui_kit_approach(g_intro, 1.0f, 3.2f);
    build_visuals();
    ui_rect_t searchbar, projects, actions;
    ui_project_center_layout(window_w, window_h, &searchbar, &projects, &actions);
    int interactive = !ui_windows_any_open();
    float ease = 1.0f - (1.0f - g_intro) * (1.0f - g_intro);
    int slide = (int)((1.0f - ease) * 14.0f);

    window_fill_rect(0, 0, window_w, window_h, UI_RGB(UI_COLOR_BLACK_MUTED));
    window_fill_rect(0, 0, searchbar.w, searchbar.h, UI_RGB(UI_COLOR_HEADER));
    window_fill_rect(0, searchbar.h - 1, searchbar.w, 1, UI_RGB(UI_COLOR_SURFACE_BORDER));
    {
        int lx = 18, ly = (searchbar.h - 32) / 2;
        ui_kit_fill_corners(lx, ly, 32, 32, 9, 1, 1, UI_RGB(UI_COLOR_ACCENT_BRIGHT), 255);
        if (g_logo_tex) window_draw_texture_tinted(g_logo_tex, lx + (32 - g_logo_w) / 2, ly + (32 - g_logo_h) / 2, g_logo_w, g_logo_h, UI_RGB(UI_COLOR_HEADER));
        if (g_brand_tex) window_draw_texture_tinted(g_brand_tex, lx + 44, ly + (32 - g_brand_h) / 2, g_brand_w, g_brand_h, UI_RGB(UI_COLOR_TEXT_BRIGHT));
        {
            int sw = window_w - 44 - g_brand_w - 140;
            if (sw > 320) sw = 320;
            if (sw >= 130) {
                int sx = window_w - 16 - sw, sy = (searchbar.h - 34) / 2;
                if (interactive) {
                    text_field_update(&g_filter, sx + 30, sy, sw - 30, 34, sw - 30);
                    if (g_filter.focused && !g_filter_input) { window_start_text_input(); g_filter_input = 1; }
                    else if (!g_filter.focused && g_filter_input) { window_stop_text_input(); g_filter_input = 0; }
                    if (ui_kit_hover(sx, sy, sw, 34)) window_set_cursor(3);
                }
                ui_kit_round_box(sx, sy, sw, 34, 17, UI_RGB(UI_COLOR_SURFACE_BASE),
                                 UI_RGB(g_filter.focused ? UI_COLOR_ACCENT_BRIGHT : UI_COLOR_SURFACE_BORDER));
                icon_atlas_draw_tinted(ICON_search, sx + 12, sy + 9, 16, UI_RGB(UI_COLOR_TEXT_MUTED));
                if (g_filter.text[0] == '\0') ui_kit_text(tr("Search projects"), 13, sx + 38, sy + (34 - ui_kit_text_height("Ag", 13)) / 2, UI_RGB(UI_COLOR_TEXT_DISABLED));
                else {
                    char fitted[TEXT_FIELD_MAX_LEN];
                    ui_kit_fit_text(g_filter.text, 14, sw - 56, fitted, (int)sizeof(fitted));
                    ui_kit_text(fitted, 14, sx + 38, sy + (34 - ui_kit_text_height(fitted, 14)) / 2, UI_RGB(UI_COLOR_TEXT_BRIGHT));
                    if (g_filter.focused && (window_ticks() / 530u) % 2u == 0u) {
                        int cx = sx + 38 + ui_kit_text_width(fitted, 14) + 1;
                        window_fill_rect(cx, sy + 8, 1, 18, UI_RGB(UI_COLOR_ACCENT_BRIGHT));
                    }
                }
            }
        }
    }

    projects.y += slide; actions.y += slide;
    draw_card(&projects);
    draw_card(&actions);
    if (g_title_tex) window_draw_texture(g_title_tex, projects.x + LIST_PADDING, projects.y + 16, g_title_w, g_title_h);
    if (g_subtitle_tex) window_draw_texture_tinted(g_subtitle_tex, projects.x + LIST_PADDING, projects.y + 42, g_subtitle_w, g_subtitle_h, UI_RGB(UI_COLOR_TEXT_MUTED));

    int list_top = projects.y + 74;
    int list_w = projects.w - LIST_PADDING * 2;
    int visible = (projects.h - 74 - 14) / ROW_HEIGHT;
    if (visible < 1) visible = 1;
    int count = g_filtered_count;
    int total = project_catalog_count();
    int max_first = count > visible ? count - visible : 0;
    int mx = window_mouse_x(), my = window_mouse_y();
    if (g_scroll_first > max_first) g_scroll_first = max_first;
    if (interactive && ui_point_in_rect(mx, my, projects.x + LIST_PADDING, list_top,
                                         list_w, visible * ROW_HEIGHT) && window_mouse_wheel_delta() != 0) {
        g_scroll_first -= window_mouse_wheel_delta();
        if (g_scroll_first < 0) g_scroll_first = 0;
        if (g_scroll_first > max_first) g_scroll_first = max_first;
    }
    if (interactive && !g_filter.focused) {
        int pos = filtered_position(g_selected);
        if (window_key_just_pressed_up() && count > 0) {
            if (pos < 0) pos = 0; else if (pos > 0) pos--;
            g_selected = g_filtered[pos];
        }
        if (window_key_just_pressed_down() && count > 0) {
            if (pos < 0) pos = 0; else if (pos + 1 < count) pos++;
            g_selected = g_filtered[pos];
        }
        pos = filtered_position(g_selected);
        if (pos >= 0 && pos < g_scroll_first) g_scroll_first = pos;
        if (pos >= visible + g_scroll_first) g_scroll_first = pos - visible + 1;
        if (g_scroll_first > max_first) g_scroll_first = max_first;
        if (g_selected >= 0 && g_selected < total) {
            const project_catalog_entry_t *entry = project_catalog_get(g_selected);
            if (entry) snprintf(g_selected_path, sizeof(g_selected_path), "%s", entry->path);
        }
        if (window_key_just_pressed_enter()) open_selected_project();
    }
    if (count == 0) {
        int bx = projects.x + LIST_PADDING, bw = list_w, bh = 150;
        ui_kit_round_box(bx, list_top, bw, bh, 10, UI_RGB(UI_COLOR_SURFACE_BASE), UI_RGB(UI_COLOR_SURFACE_BORDER));
        icon_atlas_draw_tinted(ICON_folder, bx + (bw - 40) / 2, list_top + 26, 40, UI_RGB(UI_COLOR_TEXT_DISABLED));
        {
            const char *line = total == 0 ? tr("No recent projects. Create or import one to begin.") : tr("No projects match your search.");
            char fitted[200];
            ui_kit_fit_text(line, 13, bw - 24, fitted, (int)sizeof(fitted));
            ui_kit_text(fitted, 13, bx + (bw - ui_kit_text_width(fitted, 13)) / 2, list_top + 84, UI_RGB(UI_COLOR_TEXT_MUTED));
        }
    } else {
        for (int k = g_scroll_first; k < count && k < g_scroll_first + visible; k++) {
            int i = g_filtered[k];
            int ry = list_top + (k - g_scroll_first) * ROW_HEIGHT;
            int selected = i == g_selected;
            int hover = interactive && ui_kit_hover(projects.x + LIST_PADDING, ry, list_w, ROW_HEIGHT - 5);
            float a = ui_kit_anim_value(0x20000000u + (unsigned)i * 7u, hover || selected);
            ui_color_t fill = selected ? ui_kit_blend(UI_COLOR_SURFACE_RAISED, UI_COLOR_BUTTON_BLUE, 0.28f) : ui_kit_blend(UI_COLOR_SURFACE_BASE, UI_COLOR_SURFACE_RAISED, a);
            ui_color_t border = selected ? UI_COLOR_BUTTON_BLUE : ui_kit_blend(UI_COLOR_SURFACE_BORDER, UI_COLOR_BORDER_STRONG, a);
            project_visual_t *v = &g_visuals[i];
            int rx = projects.x + LIST_PADDING;
            int tx = rx + 14 + 44 + 12;
            int name_max = list_w - 14 - 44 - 12 - v->date_w - 30;
            int path_max = list_w - 14 - 44 - 12 - 14;
            ui_kit_round_box(rx, ry, list_w, ROW_HEIGHT - 5, 9, UI_RGB(fill), UI_RGB(border));
            if (selected) ui_kit_fill_corners(rx, ry + 10, 3, ROW_HEIGHT - 5 - 20, 1, 1, 1, UI_RGB(UI_COLOR_ACCENT_BRIGHT), 255);
            ui_kit_fill_corners(rx + 14, ry + (ROW_HEIGHT - 5 - 40) / 2, 40, 40, 10, 1, 1,
                                UI_RGB(ui_kit_blend(UI_COLOR_SURFACE_PANEL, UI_COLOR_ACCENT_BRIGHT, selected ? 0.34f : 0.2f)), 255);
            if (v->letter_tex) window_draw_texture_tinted(v->letter_tex, rx + 14 + (40 - v->letter_w) / 2, ry + (ROW_HEIGHT - 5 - v->letter_h) / 2,
                                                          v->letter_w, v->letter_h, UI_RGB(UI_COLOR_ACCENT_BRIGHT));
            if (name_max < 60) name_max = 60;
            if (v->name_fit != name_max) {
                char fitted[PROJECT_CATALOG_NAME_MAX + 8];
                if (v->name_tex) window_destroy_texture(v->name_tex);
                ui_kit_fit_text_weight(v->name, FONT_WEIGHT_BOLD, 14, name_max, fitted, (int)sizeof(fitted));
                v->name_tex = ui_make_text_texture(fitted, FONT_WEIGHT_BOLD, 14, &v->name_w, &v->name_h);
                v->name_fit = name_max;
            }
            if (v->path_fit != path_max) {
                char fitted[PROJECT_CATALOG_PATH_MAX + 8];
                if (v->path_tex) window_destroy_texture(v->path_tex);
                ui_kit_fit_text_weight(v->path, FONT_WEIGHT_REGULAR, 11, path_max, fitted, (int)sizeof(fitted));
                v->path_tex = ui_make_text_texture(fitted, FONT_WEIGHT_REGULAR, 11, &v->path_w, &v->path_h);
                v->path_fit = path_max;
            }
            if (v->name_tex) window_draw_texture_tinted(v->name_tex, tx, ry + 9, v->name_w, v->name_h, UI_RGB(UI_COLOR_TEXT_BRIGHT));
            if (v->path_tex) window_draw_texture_tinted(v->path_tex, tx, ry + 31, v->path_w, v->path_h, UI_RGB(UI_COLOR_TEXT_MUTED));
            if (v->date_tex) window_draw_texture_tinted(v->date_tex, rx + list_w - v->date_w - 14, ry + 11, v->date_w, v->date_h, UI_RGB(UI_COLOR_TEXT_FAINT));
        }
        if (count > visible) {
            int track_h = visible * ROW_HEIGHT - 5, thumb_h = track_h * visible / count;
            int tx = projects.x + projects.w - 9;
            int thumb_y;
            if (thumb_h < 24) thumb_h = 24;
            thumb_y = list_top + (max_first > 0 ? (track_h - thumb_h) * g_scroll_first / max_first : 0);
            ui_kit_fill_corners(tx, thumb_y, 3, thumb_h, 1, 1, 1, UI_RGB(UI_COLOR_SCROLL_THUMB), 255);
        }
    }
    int touch = window_pointer_is_touch();
    int activate = -1;
    if (interactive && count > 0 && ui_point_in_rect(mx, my, projects.x + LIST_PADDING, list_top, list_w, visible * ROW_HEIGHT)) {
        int row = (my - list_top) / ROW_HEIGHT;
        int hit = g_scroll_first + row;
        int inside_row = (my - list_top) % ROW_HEIGHT < ROW_HEIGHT - 5;
        if (hit < count && inside_row) window_set_cursor(4);
        if (window_mouse_left_just_pressed() && hit < count && inside_row) {
            if (touch) {
                g_press_project = hit;
                g_press_y = my;
                g_press_first = g_scroll_first;
                g_press_moved = 0;
            } else {
                activate = hit;
            }
        }
    }
    if (touch && g_press_project >= 0) {
        if (window_mouse_left_down()) {
            int rows = (g_press_y - my) / ROW_HEIGHT;
            if (g_press_y - my > 12 || my - g_press_y > 12) g_press_moved = 1;
            if (g_press_moved) {
                g_scroll_first = g_press_first + rows;
                if (g_scroll_first < 0) g_scroll_first = 0;
                if (g_scroll_first > max_first) g_scroll_first = max_first;
            }
        } else {
            if (!g_press_moved) activate = g_press_project;
            g_press_project = -1;
        }
    }
    if (activate >= 0 && activate < count) {
        int catalog = g_filtered[activate];
        int double_click = (g_last_clicked_project == catalog &&
                            g_clock_seconds - g_last_project_click_seconds <= 0.45f);
        g_selected = catalog;
        g_filter.focused = 0;
        snprintf(g_selected_path, sizeof(g_selected_path), "%s", g_visuals[catalog].path);
        if (double_click) open_selected_project();
        g_last_clicked_project = catalog;
        g_last_project_click_seconds = g_clock_seconds;
    }

    {
        const char *heading = tr("Get started");
        int ax = actions.x + 16, aw = actions.w - 32;
        ui_kit_text(heading, 14, ax, actions.y + 22, UI_RGB(UI_COLOR_TEXT_MUTED));
        for (int i = 0; i < BUTTON_COUNT; i++) {
            int by = actions.y + 56 + i * (ACTION_H + ACTION_GAP);
            int enabled = i != 2 || g_selected >= 0;
            if (action_button(i, ax, by, aw, enabled, i == 0) && interactive) {
                if (i == 0) project_dialog_open();
                else if (i == 1) file_manager_open(FILE_MANAGER_ROOT_DEVICE, FILE_MANAGER_MODE_PICK_FOLDER,
                                                   NULL, 0, on_import_project, NULL);
                else if (i == 3) packages_dialog_open();
                else if (i == 4) { settings_page_open(); app_state_open_settings(APP_SCREEN_PROJECT_CENTER); }
                else if (g_selected >= 0 && project_catalog_remove(g_selected)) {
                    g_selected = -1; g_selected_path[0] = '\0';
                    set_notice("Removed from this list. Project files were not deleted.");
                }
            }
        }
    }
    if (g_notice_time > 0.0f && g_notice_tex) {
        float f = g_notice_time > 0.4f ? 1.0f : g_notice_time / 0.4f;
        int pw = g_notice_w + 32, ph = g_notice_h + 20;
        int px = (window_w - pw) / 2, py = window_h - ph - 22;
        ui_color_t bg = ui_kit_blend(UI_COLOR_BLACK_MUTED, UI_COLOR_SURFACE_RAISED, f);
        ui_color_t bd = ui_kit_blend(UI_COLOR_BLACK_MUTED, UI_COLOR_ACCENT_BRIGHT, f);
        ui_color_t tc = ui_kit_blend(UI_COLOR_BLACK_MUTED, UI_COLOR_TEXT_BRIGHT, f);
        ui_kit_round_box(px, py, pw, ph, ph / 2, UI_RGB(bg), UI_RGB(bd));
        window_draw_texture_tinted(g_notice_tex, px + 16, py + 10, g_notice_w, g_notice_h, UI_RGB(tc));
        g_notice_time -= dt;
    }
    if (g_intro < 1.0f) {
        window_fill_rect_alpha(0, searchbar.h, window_w, window_h - searchbar.h, UI_RGB(UI_COLOR_BLACK_MUTED), (unsigned char)((1.0f - ease) * 255.0f));
    }
}

void ui_project_center_shutdown(void) {
    destroy_visuals();
    text_field_free(&g_filter);
    memset(&g_filter, 0, sizeof(g_filter));
    if (g_title_tex) window_destroy_texture(g_title_tex);
    if (g_subtitle_tex) window_destroy_texture(g_subtitle_tex);
    if (g_empty_tex) window_destroy_texture(g_empty_tex);
    if (g_notice_tex) window_destroy_texture(g_notice_tex);
    if (g_brand_tex) window_destroy_texture(g_brand_tex);
    if (g_logo_tex) window_destroy_texture(g_logo_tex);
    g_title_tex = g_subtitle_tex = g_empty_tex = g_notice_tex = g_brand_tex = g_logo_tex = NULL;
    g_selected_path[0] = '\0'; g_selected = -1;
    g_last_clicked_project = -1; g_last_project_click_seconds = -1.0f; g_clock_seconds = 0.0f;
    g_notice_time = 0.0f;
    g_filter_input = 0;
    g_ready = 0;
}
