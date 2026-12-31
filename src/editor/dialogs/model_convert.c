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

#include "editor/core/output_log.h"
#include "editor/dialogs/model_convert.h"
#include "editor/ui/dialog.h"
#include "editor/ui/kit.h"
#include "editor/ui/theme.h"
#include "editor/ui/windows.h"
#include "filesystem/path_utils.h"
#include "formats/model/model_convert.h"
#include "platform/common/window.h"

#define DEFAULT_W 560
#define DEFAULT_H 470
#define PAD 22
#define TITLE_H 44
#define CHIP_W 104
#define CHIP_H 40
#define CHIP_GAP 10
#define NOTE_LINES 6

static int g_dw = DEFAULT_W, g_dh = DEFAULT_H;
static ui_dialog_drag_t g_drag;
static ui_window_t g_win = UI_WINDOW_INIT(model_convert_dialog_is_open, model_convert_dialog_update, model_convert_dialog_draw);

static int g_open = 0;
static int g_skip = 0;
static char g_source[1024];
static char g_name[256];
static int g_source_format = -1;
static int g_target = -1;
static int g_extract = 1;
static int g_done = 0;
static int g_ok = 0;
static char g_result[256];
static model_report_t g_report;

void model_convert_dialog_open(const char *path) {
    if (path == NULL) return;
    snprintf(g_source, sizeof(g_source), "%s", path);
    path_utils_basename_copy(path, g_name, sizeof(g_name));
    g_source_format = model_convert_format_of(path);
    g_target = -1;
    g_extract = 1;
    g_done = 0;
    g_ok = 0;
    g_result[0] = '\0';
    memset(&g_report, 0, sizeof(g_report));
    g_skip = 2;
    g_open = 1;
    ui_dialog_drag_reset(&g_drag);
    ui_windows_show(&g_win);
}

int model_convert_dialog_is_open(void) { return g_open; }

static int chip_format(int slot) {
    int seen = 0, i;
    for (i = 0; i < model_convert_format_count(); i++) {
        if (i == g_source_format) continue;
        if (seen == slot) return i;
        seen++;
    }
    return -1;
}

static void chip_rect(int dx, int dy, int slot, int *x, int *y) {
    *x = dx + PAD + slot * (CHIP_W + CHIP_GAP);
    *y = dy + TITLE_H + 84;
}

static void checkbox_rect(int dx, int dy, int *x, int *y) {
    *x = dx + PAD;
    *y = dy + TITLE_H + 148;
}

static void run_conversion(void) {
    char out[1024], file[256];
    int i;
    memset(&g_report, 0, sizeof(g_report));
    g_ok = model_convert_run(g_source, g_target, g_extract, out, sizeof(out), &g_report);
    g_done = 1;
    if (g_ok) {
        path_utils_basename_copy(out, file, sizeof(file));
        snprintf(g_result, sizeof(g_result), "Saved as %s", file);
        {
            char line[400];
            snprintf(line, sizeof(line), "Converted %s to %s", g_name, file);
            output_log_push(line);
        }
    } else {
        snprintf(g_result, sizeof(g_result), "The model could not be converted");
        output_log_error(g_result);
    }
    for (i = 0; i < g_report.count; i++) output_log_push(g_report.lines[i]);
}

void model_convert_dialog_update(int window_w, int window_h) {
    int dx, dy, mx, my, cx, cy, bx, by, i, x, y;
    if (!g_open) return;
    if (g_skip > 0) { g_skip--; return; }
    ui_dialog_place(&g_drag, 1, window_w, window_h, DEFAULT_W, DEFAULT_H, DEFAULT_W, DEFAULT_H, TITLE_H, 1, &dx, &dy, &g_dw, &g_dh);
    if (!window_mouse_left_just_pressed()) return;
    mx = window_mouse_x();
    my = window_mouse_y();
    cx = dx + g_dw - PAD - 24;
    cy = dy + (TITLE_H - 24) / 2;
    bx = dx + g_dw - PAD - 120;
    by = dy + g_dh - PAD - 36;
    if (ui_dialog_close_button_hit(mx, my, cx, cy, 24) || ui_kit_clicked(bx, by, 120, 36)) { g_open = 0; return; }
    for (i = 0; chip_format(i) >= 0; i++) {
        chip_rect(dx, dy, i, &x, &y);
        if (ui_kit_clicked(x, y, CHIP_W, CHIP_H)) {
            g_target = chip_format(i);
            g_done = 0;
            return;
        }
    }
    checkbox_rect(dx, dy, &x, &y);
    if (g_target != 0 && ui_kit_clicked(x, y, g_dw - PAD * 2, 28)) {
        g_extract = !g_extract;
        g_done = 0;
        return;
    }
    if (g_target >= 0 && ui_kit_clicked(bx - 12 - 130, by, 130, 36)) run_conversion();
}

void model_convert_dialog_draw(int window_w, int window_h) {
    int dx, dy, i, x, y, forced, checked;
    char fitted[300];
    if (!g_open) return;
    ui_dialog_place(&g_drag, 0, window_w, window_h, DEFAULT_W, DEFAULT_H, DEFAULT_W, DEFAULT_H, TITLE_H, 1, &dx, &dy, &g_dw, &g_dh);
    ui_dialog_draw_backdrop(window_w, window_h);
    ui_dialog_draw_frame(dx, dy, g_dw, g_dh);
    ui_dialog_draw_titlebar(dx, dy, g_dw, TITLE_H);
    ui_kit_text("Convert Model", 17, dx + PAD, dy + (TITLE_H - ui_kit_text_height("Convert Model", 17)) / 2, UI_RGB(UI_COLOR_TEXT_BRIGHT));
    ui_dialog_draw_close_button(dx + g_dw - PAD - 24, dy + (TITLE_H - 24) / 2, 24);

    ui_kit_fit_text(g_name, 16, g_dw - PAD * 2, fitted, sizeof(fitted));
    ui_kit_text(fitted, 16, dx + PAD, dy + TITLE_H + 18, UI_RGB(UI_COLOR_TEXT_BRIGHT));
    ui_kit_text("Choose the format to convert to. The original file is kept.", 13, dx + PAD, dy + TITLE_H + 46, 160, 166, 174);

    for (i = 0; chip_format(i) >= 0; i++) {
        int format = chip_format(i);
        int chosen = format == g_target;
        chip_rect(dx, dy, i, &x, &y);
        ui_kit_round_box(x, y, CHIP_W, CHIP_H, 8, UI_RGB(UI_COLOR_SURFACE_RAISED), UI_RGB(UI_COLOR_SURFACE_BORDER));
        if (chosen) ui_kit_outline(x, y, CHIP_W, CHIP_H, 9, UI_RGB(UI_COLOR_INFO));
        ui_kit_text(model_convert_format_name(format), 16, x + (CHIP_W - ui_kit_text_width(model_convert_format_name(format), 16)) / 2, y + (CHIP_H - ui_kit_text_height("A", 16)) / 2, UI_RGB(UI_COLOR_TEXT_BRIGHT));
    }

    forced = g_target == 0;
    checked = g_extract || forced;
    checkbox_rect(dx, dy, &x, &y);
    ui_kit_round_box(x, y + 2, 22, 22, 5, UI_RGB(UI_COLOR_SURFACE_RAISED), UI_RGB(UI_COLOR_SURFACE_BORDER));
    if (checked) ui_kit_rect(x + 5, y + 7, 12, 12, 3, UI_RGB(UI_COLOR_INFO));
    ui_kit_text("Save embedded pictures as separate files", 14, x + 34, y + 4, forced ? 130 : 220, forced ? 136 : 224, forced ? 144 : 230);

    ui_kit_round_box(dx + PAD, dy + TITLE_H + 190, g_dw - PAD * 2, g_dh - TITLE_H - 190 - PAD - 52, 8, UI_RGB(UI_COLOR_SURFACE_RAISED), UI_RGB(UI_COLOR_SURFACE_BORDER));
    if (g_done) {
        ui_kit_fit_text(g_result, 14, g_dw - PAD * 2 - 28, fitted, sizeof(fitted));
        ui_kit_text(fitted, 14, dx + PAD + 14, dy + TITLE_H + 202, g_ok ? 110 : 230, g_ok ? 200 : 110, g_ok ? 130 : 110);
        for (i = 0; i < g_report.count && i < NOTE_LINES; i++) {
            ui_kit_fit_text(g_report.lines[i], 13, g_dw - PAD * 2 - 28, fitted, sizeof(fitted));
            ui_kit_text(fitted, 13, dx + PAD + 14, dy + TITLE_H + 230 + i * 20, 230, 180, 80);
        }
    } else {
        ui_kit_text(g_target >= 0 ? "Press Convert to start." : "Pick a format first.", 13, dx + PAD + 14, dy + TITLE_H + 202, 150, 156, 165);
    }
    ui_kit_button("Convert", dx + g_dw - PAD - 120 - 12 - 130, dy + g_dh - PAD - 36, 130, 36, g_target >= 0, 1);
    ui_kit_button("Close", dx + g_dw - PAD - 120, dy + g_dh - PAD - 36, 120, 36, 1, 0);
}

void model_convert_dialog_shutdown(void) { g_open = 0; }
