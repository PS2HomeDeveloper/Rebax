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
#include "editor/panels/problems.h"
#include "editor/development/script/code_editor.h"
#include "editor/core/diagnostics.h"
#include "editor/core/output_log.h"
#include "editor/core/workspace.h"
#include "editor/dialogs/packages.h"
#include "run/run_mode.h"
#include "editor/ui/common.h"
#include "editor/ui/kit.h"
#include "editor/ui/scrollbar.h"
#include "editor/ui/theme.h"
#include "app/i18n.h"
#include "platform/common/window.h"

#define PROBLEM_ROW_HEIGHT 22
#define OUTPUT_ROW_HEIGHT 18

static int g_tab = 0;
static int g_out_scroll = 0;
static int g_out_dragging = 0;
static int g_out_serial = -1;
static int g_tab_x[2], g_tab_wid[2];
static int g_clear_x = 0, g_clear_w = 0, g_clear_hot = 0;

static int g_scroll = 0;
static int g_dragging = 0;
static int g_hovered = -1;
static window_texture_t *g_tab_tex = NULL;
static int g_tab_w = 0, g_tab_h = 0;
static window_texture_t *g_out_tex = NULL;
static int g_out_w = 0, g_out_h = 0;
static char g_tab_cache[64];

static int total_rows(void) {
    return diagnostics_count() > 0 ? diagnostics_count() : 1;
}

void problems_update(int x, int y, int w, int h, int tab_height) {
    int body_y = y + tab_height, body_h = h - tab_height;
    int mx = window_mouse_x(), my = window_mouse_y();
    g_hovered = -1;
    g_clear_hot = 0;
    if (output_log_take_activate()) g_tab = 1;
    if (window_mouse_left_just_pressed() && my >= y && my < y + tab_height) {
        for (int t = 0; t < 2; t++)
            if (mx >= g_tab_x[t] && mx < g_tab_x[t] + g_tab_wid[t]) g_tab = t;
        if (g_tab == 1 && g_clear_w > 0 && mx >= g_clear_x && mx < g_clear_x + g_clear_w) output_log_clear(), g_tab = 1, output_log_take_activate();
    }
    if (g_tab == 1 && g_clear_w > 0 && my >= y && my < y + tab_height && mx >= g_clear_x && mx < g_clear_x + g_clear_w) g_clear_hot = 1;
    if (body_h <= 0) return;
    if (g_tab == 1) {
        int content_h = output_log_count() * OUTPUT_ROW_HEIGHT;
        int max_scroll = content_h > body_h ? content_h - body_h : 0;
        int follow = g_out_scroll >= max_scroll - OUTPUT_ROW_HEIGHT || g_out_serial < 0;
        if (g_out_serial != output_log_serial()) {
            g_out_serial = output_log_serial();
            if (follow) g_out_scroll = max_scroll;
        }
        ui_scrollbar_update(&g_out_scroll, &g_out_dragging, x, w, body_y, body_h, content_h, OUTPUT_ROW_HEIGHT);
        return;
    }
    diagnostics_update();
    int content_h = total_rows() * PROBLEM_ROW_HEIGHT;
    ui_scrollbar_update(&g_scroll, &g_dragging, x, w, body_y, body_h, content_h, PROBLEM_ROW_HEIGHT);
    if (!ui_point_in_rect(mx, my, x, body_y, w - UI_SCROLLBAR_WIDTH, body_h)) return;
    int row = (my - body_y + g_scroll) / PROBLEM_ROW_HEIGHT;
    if (diagnostics_state() == DIAGNOSTICS_UNAVAILABLE && diagnostics_count() == 0) {
        if (window_mouse_left_just_pressed() && row == 0) packages_setup_open(run_host_platform_index());
        return;
    }
    if (row < 0 || row >= diagnostics_count()) return;
    g_hovered = row;
    if (window_mouse_left_just_pressed()) {
        const diagnostic_t *item = diagnostics_get(row);
        if (item != NULL) {
            code_editor_goto(item->line, item->column);
            editor_workspace_activate_script();
        }
    }
}

static void draw_line(const char *text, int x, int y, unsigned char tint) {
    int tw = 0, th = 0;
    window_texture_t *tex = ui_make_text_texture(text, FONT_WEIGHT_REGULAR, 11, &tw, &th);
    if (tex == NULL) return;
    window_draw_texture_tinted(tex, x, y + (PROBLEM_ROW_HEIGHT - th) / 2, tw, th, tint, tint, tint);
    window_destroy_texture(tex);
}

void problems_draw(int x, int y, int w, int h, int tab_height) {
    static unsigned revision_seen = 0;
    if (revision_seen != ui_theme_revision()) {
        problems_shutdown();
        revision_seen = ui_theme_revision();
    }
    int body_y = y + tab_height, body_h = h - tab_height;
    char label[64];
    int errors = diagnostics_error_count(), warnings = diagnostics_warning_count();
    if (errors + warnings > 0) snprintf(label, sizeof(label), "%s (%d)", tr("Problems"), errors + warnings);
    else snprintf(label, sizeof(label), "%s", tr("Problems"));
    if (strcmp(label, g_tab_cache) != 0) {
        if (g_tab_tex != NULL) window_destroy_texture(g_tab_tex);
        g_tab_tex = ui_make_text_texture(label, FONT_WEIGHT_REGULAR, 12, &g_tab_w, &g_tab_h);
        snprintf(g_tab_cache, sizeof(g_tab_cache), "%s", label);
    }
    if (g_out_tex == NULL) g_out_tex = ui_make_text_texture(tr("Output"), FONT_WEIGHT_REGULAR, 12, &g_out_w, &g_out_h);
    int hx = x + 6;
    for (int t = 0; t < 2; t++) {
        window_texture_t *tex = t == 0 ? g_tab_tex : g_out_tex;
        int tw = t == 0 ? g_tab_w : g_out_w, th = t == 0 ? g_tab_h : g_out_h;
        int mx = window_mouse_x(), my = window_mouse_y();
        int hot = ui_point_in_rect(mx, my, hx, y, tw + 24, tab_height);
        g_tab_x[t] = hx;
        g_tab_wid[t] = tw + 24;
        if (t == g_tab) {
            ui_kit_fill_corners(hx, y + 1, tw + 24, tab_height - 1, 5, 1, 0, UI_RGB(UI_COLOR_PANEL_BG), 255);
            window_fill_rect(hx + 5, y + 1, tw + 14, 2, UI_RGB(UI_COLOR_ACCENT_BRIGHT));
        } else if (hot) {
            ui_kit_fill_corners(hx, y + 3, tw + 24, tab_height - 4, 5, 1, 0, UI_RGB(UI_COLOR_SURFACE_CONTROL), 170);
        }
        if (tex != NULL) {
            unsigned char tint = t == g_tab ? 0xF2 : (hot ? 0xDC : 0x92);
            window_draw_texture_tinted(tex, hx + 12, y + (tab_height - th) / 2 + 1, tw, th, tint, tint, tint);
        }
        hx += tw + 26;
    }
    g_clear_w = 0;
    if (g_tab == 1) {
        int cw = 0, ch = 0;
        window_texture_t *ct = ui_make_text_texture(tr("Clear"), FONT_WEIGHT_REGULAR, 11, &cw, &ch);
        if (ct != NULL) {
            g_clear_w = cw + 20;
            g_clear_x = x + w - UI_SCROLLBAR_WIDTH - g_clear_w - 6;
            if (g_clear_hot) ui_kit_fill_corners(g_clear_x, y + 4, g_clear_w, tab_height - 8, 5, 1, 1, UI_RGB(UI_COLOR_SURFACE_CONTROL), 255);
            unsigned char tint = g_clear_hot ? 0xFF : 0xB0;
            window_draw_texture_tinted(ct, g_clear_x + 10, y + (tab_height - ch) / 2, cw, ch, tint, tint, tint);
            window_destroy_texture(ct);
        }
    }
    if (body_h <= 0) return;
    window_set_clip_rect(x, body_y, w - UI_SCROLLBAR_WIDTH, body_h);
    if (g_tab == 1) {
        int n = output_log_count();
        if (n == 0) draw_line(tr("No output yet."), x + 14, body_y, 0x90);
        for (int i = 0; i < n; i++) {
            int ry = body_y + i * OUTPUT_ROW_HEIGHT - g_out_scroll;
            if (ry + OUTPUT_ROW_HEIGHT < body_y || ry > body_y + body_h) continue;
            const char *line = output_log_get(i);
            int tw = 0, th = 0;
            window_texture_t *tex = ui_make_text_texture(line, FONT_WEIGHT_MONO, 11, &tw, &th);
            if (tex == NULL) continue;
            int bad = strstr(line, "error") != NULL || strstr(line, "Error") != NULL || strstr(line, "failed") != NULL;
            int warn = !bad && (strstr(line, "warning") != NULL || strstr(line, "Warning") != NULL || strstr(line, "not found") != NULL);
            window_draw_texture_tinted(tex, x + 14, ry + (OUTPUT_ROW_HEIGHT - th) / 2, tw, th, bad ? 0xF1 : (warn ? 0xE0 : 0xC8), bad ? 0x6C : (warn ? 0xC0 : 0xC8), bad ? 0x6C : (warn ? 0x40 : 0xC8));
            window_destroy_texture(tex);
        }
        window_clear_clip_rect();
        ui_scrollbar_draw(g_out_scroll, x, w, body_y, body_h, n * OUTPUT_ROW_HEIGHT);
        return;
    }
    if (diagnostics_count() == 0) {
        const char *message = tr("No problems found.");
        if (diagnostics_state() == DIAGNOSTICS_UNAVAILABLE) message = tr("Download the required tools to check for errors. Tap here.");
        else if (diagnostics_state() == DIAGNOSTICS_CHECKING) message = tr("Checking...");
        draw_line(message, x + 14, body_y - g_scroll, 0xB0);
    } else {
        for (int i = 0; i < diagnostics_count(); i++) {
            int ry = body_y + i * PROBLEM_ROW_HEIGHT - g_scroll;
            if (ry + PROBLEM_ROW_HEIGHT < body_y || ry > body_y + body_h) continue;
            const diagnostic_t *item = diagnostics_get(i);
            char where[200];
            if (i == g_hovered) window_fill_rect(x, ry, w, PROBLEM_ROW_HEIGHT, UI_RGB(UI_COLOR_SURFACE_CONTROL));
            if (item->severity == DIAGNOSTIC_ERROR) window_fill_rect(x + 12, ry + 7, 8, 8, UI_RGB(UI_COLOR_DANGER));
            else window_fill_rect(x + 12, ry + 7, 8, 8, UI_RGB(UI_COLOR_WARNING));
            draw_line(item->message, x + 30, ry, 0xE6);
            snprintf(where, sizeof(where), "%s:%d:%d", item->file, item->line, item->column);
            int tw = 0, th = 0;
            window_texture_t *tex = ui_make_text_texture(where, FONT_WEIGHT_MONO, 10, &tw, &th);
            if (tex != NULL) {
                int tx = x + w - UI_SCROLLBAR_WIDTH - tw - 14;
                window_fill_rect(tx - 10, ry, tw + 24, PROBLEM_ROW_HEIGHT, i == g_hovered ? UI_COLOR_SURFACE_CONTROL.r : UI_COLOR_PANEL_BG.r, i == g_hovered ? UI_COLOR_SURFACE_CONTROL.g : UI_COLOR_PANEL_BG.g, i == g_hovered ? UI_COLOR_SURFACE_CONTROL.b : UI_COLOR_PANEL_BG.b);
                window_draw_texture_tinted(tex, tx, ry + (PROBLEM_ROW_HEIGHT - th) / 2, tw, th, UI_RGB(UI_COLOR_TEXT_MUTED));
                window_destroy_texture(tex);
            }
        }
    }
    window_clear_clip_rect();
    ui_scrollbar_draw(g_scroll, x, w, body_y, body_h, total_rows() * PROBLEM_ROW_HEIGHT);
}

void problems_shutdown(void) {
    if (g_tab_tex != NULL) { window_destroy_texture(g_tab_tex); g_tab_tex = NULL; }
    if (g_out_tex != NULL) { window_destroy_texture(g_out_tex); g_out_tex = NULL; }
    g_tab_cache[0] = '\0';
}
