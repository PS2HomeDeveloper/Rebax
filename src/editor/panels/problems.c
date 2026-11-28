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
#include "editor/panels/code_editor.h"
#include "editor/core/diagnostics.h"
#include "editor/core/workspace.h"
#include "editor/dialogs/packages.h"
#include "editor/ui/base.h"
#include "editor/ui/scrollbar.h"
#include "editor/ui/theme.h"
#include "core/i18n.h"
#include "platform/common/window.h"

#define PROBLEM_ROW_HEIGHT 22

static int g_scroll = 0;
static int g_dragging = 0;
static int g_hovered = -1;
static window_texture_t *g_tab_tex = NULL;
static int g_tab_w = 0, g_tab_h = 0;
static char g_tab_cache[64];

static int total_rows(void) {
    return diagnostics_count() > 0 ? diagnostics_count() : 1;
}

void problems_update(int x, int y, int w, int h, int tab_height) {
    int body_y = y + tab_height, body_h = h - tab_height;
    int mx = window_mouse_x(), my = window_mouse_y();
    g_hovered = -1;
    if (body_h <= 0) return;
    diagnostics_update();
    int content_h = total_rows() * PROBLEM_ROW_HEIGHT;
    ui_scrollbar_update(&g_scroll, &g_dragging, x, w, body_y, body_h, content_h, PROBLEM_ROW_HEIGHT);
    if (!ui_point_in_rect(mx, my, x, body_y, w - UI_SCROLLBAR_WIDTH, body_h)) return;
    int row = (my - body_y + g_scroll) / PROBLEM_ROW_HEIGHT;
    if (diagnostics_state() == DIAGNOSTICS_UNAVAILABLE && diagnostics_count() == 0) {
        if (window_mouse_left_just_pressed() && row == 0) packages_dialog_open();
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
    window_fill_rect(x + 8, y + tab_height - 2, g_tab_w + 20, 2, UI_RGB(UI_COLOR_BUTTON_BLUE));
    if (g_tab_tex != NULL) window_draw_texture(g_tab_tex, x + 18, y + (tab_height - g_tab_h) / 2 - 1, g_tab_w, g_tab_h);
    if (body_h <= 0) return;
    window_set_clip_rect(x, body_y, w - UI_SCROLLBAR_WIDTH, body_h);
    if (diagnostics_count() == 0) {
        const char *message = tr("No problems found.");
        if (diagnostics_state() == DIAGNOSTICS_UNAVAILABLE) message = tr("Install an SDK package to enable error checking.");
        else if (diagnostics_state() == DIAGNOSTICS_CHECKING) message = tr("Checking...");
        draw_line(message, x + 14, body_y - g_scroll, 0xB0);
    } else {
        for (int i = 0; i < diagnostics_count(); i++) {
            int ry = body_y + i * PROBLEM_ROW_HEIGHT - g_scroll;
            if (ry + PROBLEM_ROW_HEIGHT < body_y || ry > body_y + body_h) continue;
            const diagnostic_t *item = diagnostics_get(i);
            char where[200];
            if (i == g_hovered) window_fill_rect(x, ry, w, PROBLEM_ROW_HEIGHT, UI_RGB(UI_COLOR_SURFACE_CONTROL));
            if (item->severity == DIAGNOSTIC_ERROR) window_fill_rect(x + 12, ry + 7, 8, 8, 0xF1, 0x4C, 0x4C);
            else window_fill_rect(x + 12, ry + 7, 8, 8, 0xCC, 0xA7, 0x00);
            draw_line(item->message, x + 30, ry, 0xE6);
            snprintf(where, sizeof(where), "%s:%d:%d", item->file, item->line, item->column);
            int tw = 0, th = 0;
            window_texture_t *tex = ui_make_text_texture(where, FONT_WEIGHT_MONO, 10, &tw, &th);
            if (tex != NULL) {
                int tx = x + w - UI_SCROLLBAR_WIDTH - tw - 14;
                window_fill_rect(tx - 10, ry, tw + 24, PROBLEM_ROW_HEIGHT, i == g_hovered ? UI_COLOR_SURFACE_CONTROL.r : UI_COLOR_PANEL_BG.r, i == g_hovered ? UI_COLOR_SURFACE_CONTROL.g : UI_COLOR_PANEL_BG.g, i == g_hovered ? UI_COLOR_SURFACE_CONTROL.b : UI_COLOR_PANEL_BG.b);
                window_draw_texture_tinted(tex, tx, ry + (PROBLEM_ROW_HEIGHT - th) / 2, tw, th, 0x80, 0x88, 0x96);
                window_destroy_texture(tex);
            }
        }
    }
    window_clear_clip_rect();
    ui_scrollbar_draw(g_scroll, x, w, body_y, body_h, total_rows() * PROBLEM_ROW_HEIGHT);
}

void problems_shutdown(void) {
    if (g_tab_tex != NULL) { window_destroy_texture(g_tab_tex); g_tab_tex = NULL; }
    g_tab_cache[0] = '\0';
}
