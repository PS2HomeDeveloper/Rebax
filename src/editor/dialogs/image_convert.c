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
#include "editor/dialogs/image_convert.h"
#include "editor/ui/dialog.h"
#include "editor/ui/kit.h"
#include "editor/ui/theme.h"
#include "editor/ui/windows.h"
#include "filesystem/path_utils.h"
#include "formats/image/image_convert.h"
#include "platform/common/window.h"

#define DEFAULT_W 560
#define DEFAULT_H 600
#define MIN_H 520
#define PAD 22
#define TITLE_H 44
#define CHIP_W 104
#define CHIP_H 36
#define CHIP_GAP 10
#define PER_ROW 4
#define SMALL_W 92
#define SMALL_GAP 8

static const int PERCENTS[] = { 25, 50, 100, 200 };
static const char *const PERCENT_NAMES[] = { "25%", "50%", "100%", "200%" };
static const int QUALITIES[] = { 60, 80, 90, 100 };
static const char *const QUALITY_NAMES[] = { "Small", "Good", "High", "Best" };
static const int DEPTHS[] = { 4, 8, 16, 24, 32 };
static const char *const DEPTH_NAMES[] = { "16 colors", "256 colors", "Thousands", "Full color", "With alpha" };

static int g_dw = DEFAULT_W, g_dh = DEFAULT_H;
static ui_dialog_drag_t g_drag;
static ui_window_t g_win = UI_WINDOW_INIT(image_convert_dialog_is_open, image_convert_dialog_update, image_convert_dialog_draw);

static int g_open = 0;
static int g_skip = 0;
static char g_source[1024];
static char g_name[256];
static char g_info_line[200];
static image_info_t g_info;
static int g_source_target = -1;
static int g_target = -1;
static int g_percent = 2;
static int g_quality = 2;
static int g_depth = 1;
static int g_done = 0;
static int g_ok = 0;
static char g_result[256];
static image_report_t g_report;

static void build_info_line(void) {
    char size[40], colors[40];
    if (!g_info.ok) {
        snprintf(g_info_line, sizeof(g_info_line), "This picture could not be opened.");
        return;
    }
    if (g_info.file_size >= 1048576) snprintf(size, sizeof(size), "%.1f MB", (double)g_info.file_size / 1048576.0);
    else snprintf(size, sizeof(size), "%ld KB", (g_info.file_size + 1023) / 1024);
    if (g_info.colors > 256) snprintf(colors, sizeof(colors), "many colors");
    else snprintf(colors, sizeof(colors), "%d colors", g_info.colors);
    snprintf(g_info_line, sizeof(g_info_line), "%s  -  %d x %d  -  %s  -  %s%s  -  %s", g_info.format, g_info.width, g_info.height, colors,
             g_info.has_alpha ? "transparent" : "solid", g_info.frames > 1 ? "  -  animated" : "", size);
}

void image_convert_dialog_open(const char *path) {
    if (path == NULL) return;
    snprintf(g_source, sizeof(g_source), "%s", path);
    path_utils_basename_copy(path, g_name, sizeof(g_name));
    g_source_target = image_convert_target_of(path);
    image_convert_info(path, &g_info);
    build_info_line();
    g_target = -1;
    g_percent = 2;
    g_quality = 2;
    g_depth = 1;
    g_done = 0;
    g_ok = 0;
    g_result[0] = '\0';
    memset(&g_report, 0, sizeof(g_report));
    g_skip = 2;
    g_open = 1;
    ui_dialog_drag_reset(&g_drag);
    ui_windows_show(&g_win);
}

int image_convert_dialog_is_open(void) { return g_open; }

static int chip_target(int slot) {
    int seen = 0, i;
    for (i = 0; i < IMAGE_TARGET_COUNT; i++) {
        if (i == g_source_target) continue;
        if (seen == slot) return i;
        seen++;
    }
    return -1;
}

static int target_rows(void) {
    int count = IMAGE_TARGET_COUNT - (g_source_target >= 0 ? 1 : 0);
    return (count + PER_ROW - 1) / PER_ROW;
}

static void target_rect(int dx, int dy, int slot, int *x, int *y) {
    *x = dx + PAD + (slot % PER_ROW) * (CHIP_W + CHIP_GAP);
    *y = dy + TITLE_H + 86 + (slot / PER_ROW) * (CHIP_H + 8);
}

static int size_label_y(int dy) { return dy + TITLE_H + 86 + target_rows() * (CHIP_H + 8) + 6; }

static void small_rect(int dx, int row_y, int slot, int *x, int *y) {
    *x = dx + PAD + slot * (SMALL_W + SMALL_GAP);
    *y = row_y;
}

static int option_count(void) {
    if (image_convert_has_quality(g_target)) return 4;
    if (image_convert_has_depth(g_target)) return g_target == IMAGE_TARGET_TM2 ? 5 : 4;
    return 0;
}

static int *option_value(void) {
    return image_convert_has_quality(g_target) ? &g_quality : &g_depth;
}

static void new_size(int *w, int *h) {
    long nw = ((long)g_info.width * PERCENTS[g_percent] + 50) / 100, nh = ((long)g_info.height * PERCENTS[g_percent] + 50) / 100;
    *w = (int)(nw < 1 ? 1 : nw);
    *h = (int)(nh < 1 ? 1 : nh);
}

static void run_conversion(void) {
    char out[1024], file[256], line[400];
    image_convert_options_t options;
    int i;
    image_convert_options_default(g_target, &options);
    options.percent = PERCENTS[g_percent];
    options.quality = QUALITIES[g_quality];
    options.depth = DEPTHS[g_depth];
    if (g_target == IMAGE_TARGET_TIM && options.depth == 32) options.depth = 24;
    memset(&g_report, 0, sizeof(g_report));
    g_ok = image_convert_run(g_source, g_target, &options, out, sizeof(out), &g_report);
    g_done = 1;
    if (g_ok) {
        path_utils_basename_copy(out, file, sizeof(file));
        snprintf(g_result, sizeof(g_result), "Saved as %s", file);
        snprintf(line, sizeof(line), "Converted %s to %s", g_name, file);
        output_log_push(line);
    } else {
        snprintf(g_result, sizeof(g_result), "The picture could not be converted");
        output_log_error(g_result);
    }
    for (i = 0; i < g_report.count; i++) output_log_push(g_report.lines[i]);
}

static int options_row_y(int dy) { return size_label_y(dy) + 22 + CHIP_H + 30; }

void image_convert_dialog_update(int window_w, int window_h) {
    int dx, dy, mx, my, cx, cy, bx, by, i, x, y, n, row_y;
    if (!g_open) return;
    if (g_skip > 0) { g_skip--; return; }
    ui_dialog_place(&g_drag, 1, window_w, window_h, DEFAULT_W, DEFAULT_H, DEFAULT_W, MIN_H, TITLE_H, 1, &dx, &dy, &g_dw, &g_dh);
    if (!window_mouse_left_just_pressed()) return;
    mx = window_mouse_x();
    my = window_mouse_y();
    cx = dx + g_dw - PAD - 24;
    cy = dy + (TITLE_H - 24) / 2;
    bx = dx + g_dw - PAD - 120;
    by = dy + g_dh - PAD - 36;
    if (ui_dialog_close_button_hit(mx, my, cx, cy, 24) || ui_kit_clicked(bx, by, 120, 36)) { g_open = 0; return; }
    for (i = 0; chip_target(i) >= 0; i++) {
        target_rect(dx, dy, i, &x, &y);
        if (ui_kit_clicked(x, y, CHIP_W, CHIP_H)) {
            g_target = chip_target(i);
            g_quality = 2;
            g_depth = 1;
            g_done = 0;
            return;
        }
    }
    row_y = size_label_y(dy) + 22;
    for (i = 0; i < 4; i++) {
        small_rect(dx, row_y, i, &x, &y);
        if (ui_kit_clicked(x, y, SMALL_W, CHIP_H)) {
            g_percent = i;
            g_done = 0;
            return;
        }
    }
    n = option_count();
    row_y = options_row_y(dy);
    for (i = 0; i < n; i++) {
        small_rect(dx, row_y, i, &x, &y);
        if (ui_kit_clicked(x, y, SMALL_W, CHIP_H)) {
            *option_value() = i;
            g_done = 0;
            return;
        }
    }
    if (g_target >= 0 && g_info.ok && ui_kit_clicked(bx - 12 - 130, by, 130, 36)) run_conversion();
}

static void draw_chip(int x, int y, int w, const char *text, int chosen) {
    ui_kit_round_box(x, y, w, CHIP_H, 8, UI_RGB(UI_COLOR_SURFACE_RAISED), UI_RGB(UI_COLOR_SURFACE_BORDER));
    if (chosen) ui_kit_outline(x, y, w, CHIP_H, 9, UI_RGB(UI_COLOR_INFO));
    ui_kit_text(text, 15, x + (w - ui_kit_text_width(text, 15)) / 2, y + (CHIP_H - ui_kit_text_height("A", 15)) / 2, UI_RGB(UI_COLOR_TEXT_BRIGHT));
}

void image_convert_dialog_draw(int window_w, int window_h) {
    int dx, dy, i, x, y, n, row_y, notes_y;
    char fitted[300], text[120];
    if (!g_open) return;
    ui_dialog_place(&g_drag, 0, window_w, window_h, DEFAULT_W, DEFAULT_H, DEFAULT_W, MIN_H, TITLE_H, 1, &dx, &dy, &g_dw, &g_dh);
    ui_dialog_draw_backdrop(window_w, window_h);
    ui_dialog_draw_frame(dx, dy, g_dw, g_dh);
    ui_dialog_draw_titlebar(dx, dy, g_dw, TITLE_H);
    ui_kit_text("Convert Picture", 17, dx + PAD, dy + (TITLE_H - ui_kit_text_height("Convert Picture", 17)) / 2, UI_RGB(UI_COLOR_TEXT_BRIGHT));
    ui_dialog_draw_close_button(dx + g_dw - PAD - 24, dy + (TITLE_H - 24) / 2, 24);

    ui_kit_fit_text(g_name, 16, g_dw - PAD * 2, fitted, sizeof(fitted));
    ui_kit_text(fitted, 16, dx + PAD, dy + TITLE_H + 14, UI_RGB(UI_COLOR_TEXT_BRIGHT));
    ui_kit_fit_text(g_info_line, 13, g_dw - PAD * 2, fitted, sizeof(fitted));
    ui_kit_text(fitted, 13, dx + PAD, dy + TITLE_H + 40, 160, 166, 174);
    ui_kit_text("Convert to", 13, dx + PAD, dy + TITLE_H + 64, 200, 205, 212);

    for (i = 0; chip_target(i) >= 0; i++) {
        target_rect(dx, dy, i, &x, &y);
        draw_chip(x, y, CHIP_W, image_convert_target_name(chip_target(i)), chip_target(i) == g_target);
    }

    y = size_label_y(dy);
    if (g_info.ok) {
        int nw, nh;
        new_size(&nw, &nh);
        snprintf(text, sizeof(text), "Size  (result %d x %d)", nw, nh);
    } else {
        snprintf(text, sizeof(text), "Size");
    }
    ui_kit_text(text, 13, dx + PAD, y, 200, 205, 212);
    row_y = y + 22;
    for (i = 0; i < 4; i++) {
        small_rect(dx, row_y, i, &x, &y);
        draw_chip(x, y, SMALL_W, PERCENT_NAMES[i], i == g_percent);
    }

    n = option_count();
    row_y = options_row_y(dy);
    if (n > 0) {
        ui_kit_text(image_convert_has_quality(g_target) ? "Quality" : "Colors", 13, dx + PAD, row_y - 22, 200, 205, 212);
        for (i = 0; i < n; i++) {
            const char *label = image_convert_has_quality(g_target) ? (g_target == IMAGE_TARGET_WEBP && i == 3 ? "Lossless" : QUALITY_NAMES[i]) : DEPTH_NAMES[i];
            small_rect(dx, row_y, i, &x, &y);
            draw_chip(x, y, SMALL_W, label, i == *option_value());
        }
    }

    notes_y = row_y + CHIP_H + 16;
    ui_kit_round_box(dx + PAD, notes_y, g_dw - PAD * 2, dy + g_dh - PAD - 52 - notes_y, 8, UI_RGB(UI_COLOR_SURFACE_RAISED), UI_RGB(UI_COLOR_SURFACE_BORDER));
    if (g_done) {
        ui_kit_fit_text(g_result, 14, g_dw - PAD * 2 - 28, fitted, sizeof(fitted));
        ui_kit_text(fitted, 14, dx + PAD + 14, notes_y + 10, g_ok ? 110 : 230, g_ok ? 200 : 110, g_ok ? 130 : 110);
        for (i = 0; i < g_report.count; i++) {
            if (notes_y + 36 + (i + 1) * 20 > dy + g_dh - PAD - 52) break;
            ui_kit_fit_text(g_report.lines[i], 13, g_dw - PAD * 2 - 28, fitted, sizeof(fitted));
            ui_kit_text(fitted, 13, dx + PAD + 14, notes_y + 36 + i * 20, 230, 180, 80);
        }
    } else {
        ui_kit_text(!g_info.ok ? "This picture cannot be converted." : (g_target >= 0 ? "Press Convert to start. The original file is kept." : "Pick a format first."), 13, dx + PAD + 14, notes_y + 10, 150, 156, 165);
    }
    ui_kit_button("Convert", dx + g_dw - PAD - 120 - 12 - 130, dy + g_dh - PAD - 36, 130, 36, g_target >= 0 && g_info.ok, 1);
    ui_kit_button("Close", dx + g_dw - PAD - 120, dy + g_dh - PAD - 36, 120, 36, 1, 0);
}

void image_convert_dialog_shutdown(void) { g_open = 0; }
