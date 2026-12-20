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

#include "run/compiled/game_window.h"

#include <stdio.h>

#include "run/compiled/android_embed.h"
#include "platform/common/window.h"
#include "editor/ui/draw_kit.h"
#include "editor/ui/dialog.h"
#include "editor/ui/windows.h"
#include "core/i18n.h"

#define TITLEBAR_HEIGHT 40
#define TOOLBAR_HEIGHT 44
#define BUTTON_HEIGHT 30
#define CLOSE_SIZE 22
#define VIEW_MARGIN 8

static int g_open;
static int g_close_requested;
static int g_restart_requested;
static int g_game_w = 1280;
static int g_game_h = 720;
static int g_frame_w;
static int g_frame_h;
static window_texture_t *g_texture;
static int g_texture_w;
static int g_texture_h;
static int g_buttons_down;
static int g_last_x = -1;
static int g_last_y = -1;
static ui_dialog_drag_t g_drag;

static int window_is_open(void) { return g_open; }
static void window_update(int window_w, int window_h);
static void window_draw(int window_w, int window_h);

static ui_window_t g_window = UI_WINDOW_INIT(window_is_open, window_update, window_draw);

static void release_texture(void) {
    window_destroy_texture(g_texture);
    g_texture = NULL;
    g_texture_w = 0;
    g_texture_h = 0;
}

static void place_window(int interactive, int window_w, int window_h, int *x, int *y, int *w, int *h) {
    int def_w = g_game_w + VIEW_MARGIN * 2;
    int def_h = g_game_h + TITLEBAR_HEIGHT + TOOLBAR_HEIGHT + VIEW_MARGIN * 2;
    if (def_w < 520) def_w = 520;
    if (def_h < 320) def_h = 320;
    ui_dialog_place(&g_drag, interactive, window_w, window_h, def_w, def_h,
                    420, 260, TITLEBAR_HEIGHT, 1, x, y, w, h);
}

static void layout_view(int x, int y, int w, int h, int *vx, int *vy, int *vw, int *vh) {
    int fw = g_frame_w > 0 ? g_frame_w : g_game_w;
    int fh = g_frame_h > 0 ? g_frame_h : g_game_h;
    int avail_w = w - VIEW_MARGIN * 2;
    int avail_h = h - TITLEBAR_HEIGHT - TOOLBAR_HEIGHT - VIEW_MARGIN * 2;
    float scale;
    if (avail_w < 1) avail_w = 1;
    if (avail_h < 1) avail_h = 1;
    scale = (float)avail_w / (float)fw;
    if ((float)avail_h / (float)fh < scale) scale = (float)avail_h / (float)fh;
    *vw = (int)((float)fw * scale);
    *vh = (int)((float)fh * scale);
    if (*vw < 1) *vw = 1;
    if (*vh < 1) *vh = 1;
    *vx = x + VIEW_MARGIN + (avail_w - *vw) / 2;
    *vy = y + TITLEBAR_HEIGHT + TOOLBAR_HEIGHT + VIEW_MARGIN + (avail_h - *vh) / 2;
}

static int button_width(const char *label) {
    return ui_kit_text_width(label, 14) + 28;
}

static int clamp(int value, int low, int high) {
    return value < low ? low : (value > high ? high : value);
}

static void map_pointer(int vx, int vy, int vw, int vh, int *gx, int *gy) {
    int fw = g_frame_w > 0 ? g_frame_w : g_game_w;
    int fh = g_frame_h > 0 ? g_frame_h : g_game_h;
    *gx = clamp((int)((long long)(window_mouse_x() - vx) * fw / vw), 0, fw - 1);
    *gy = clamp((int)((long long)(window_mouse_y() - vy) * fh / vh), 0, fh - 1);
}

static void forward_button(int index, int sdl_button, int down_now, int gx, int gy, int inside) {
    int mask = 1 << index;
    int was_down = (g_buttons_down & mask) != 0;
    if (down_now && !was_down && inside) {
        g_buttons_down |= mask;
        android_embed_input(EMBED_INPUT_BUTTON_DOWN, gx, gy, sdl_button);
    } else if (!down_now && was_down) {
        g_buttons_down &= ~mask;
        android_embed_input(EMBED_INPUT_BUTTON_UP, gx, gy, sdl_button);
    }
}

static void window_update(int window_w, int window_h) {
    int x, y, w, h, vx, vy, vw, vh, gx, gy, inside;
    int scancode, down;
    if (!g_open) return;
    place_window(1, window_w, window_h, &x, &y, &w, &h);
    if (window_mouse_left_just_pressed() &&
        ui_dialog_close_button_hit(window_mouse_x(), window_mouse_y(), x + w - 16 - CLOSE_SIZE,
                                   y + (TITLEBAR_HEIGHT - CLOSE_SIZE) / 2, CLOSE_SIZE)) {
        g_close_requested = 1;
        return;
    }
    {
        int by = y + TITLEBAR_HEIGHT + (TOOLBAR_HEIGHT - BUTTON_HEIGHT) / 2;
        int stop_w = button_width(tr("Stop"));
        int restart_w = button_width(tr("Restart"));
        int stop_x = x + VIEW_MARGIN;
        int restart_x = stop_x + stop_w + 6;
        if (ui_kit_clicked(stop_x, by, stop_w, BUTTON_HEIGHT)) {
            g_close_requested = 1;
            return;
        }
        if (ui_kit_clicked(restart_x, by, restart_w, BUTTON_HEIGHT)) {
            g_restart_requested = 1;
            return;
        }
    }
    layout_view(x, y, w, h, &vx, &vy, &vw, &vh);
    map_pointer(vx, vy, vw, vh, &gx, &gy);
    inside = window_mouse_x() >= vx && window_mouse_x() < vx + vw &&
             window_mouse_y() >= vy && window_mouse_y() < vy + vh;
    if ((inside || g_buttons_down != 0) && (gx != g_last_x || gy != g_last_y)) {
        android_embed_input(EMBED_INPUT_MOVE, gx, gy, 0);
        g_last_x = gx;
        g_last_y = gy;
    }
    forward_button(0, 1, window_mouse_left_down(), gx, gy, inside);
    forward_button(1, 2, window_mouse_middle_down(), gx, gy, inside);
    forward_button(2, 3, window_mouse_right_down(), gx, gy, inside);
    if (inside && window_mouse_wheel_delta() != 0) {
        android_embed_input(EMBED_INPUT_WHEEL, window_mouse_wheel_delta(), 0, 0);
    }
    while (window_raw_key_next(&scancode, &down)) {
        android_embed_input(down ? EMBED_INPUT_KEY_DOWN : EMBED_INPUT_KEY_UP, scancode, 0, 0);
    }
}

static void upload_frame(void) {
    const void *pixels = NULL;
    int width = 0, height = 0, pitch = 0;
    if (!android_embed_frame(&pixels, &width, &height, &pitch) || width <= 0 || height <= 0) return;
    g_frame_w = width;
    g_frame_h = height;
    if (g_texture != NULL && (g_texture_w != width || g_texture_h != height)) release_texture();
    if (g_texture == NULL) {
        g_texture = window_create_streaming_texture(width, height);
        if (g_texture == NULL) return;
        window_texture_set_linear(g_texture);
        g_texture_w = width;
        g_texture_h = height;
    }
    if (!window_texture_update(g_texture, pixels, pitch)) release_texture();
}

static void window_draw(int window_w, int window_h) {
    int x, y, w, h, vx, vy, vw, vh;
    char title[96];
    if (!g_open) return;
    if (g_frame_w > 0) snprintf(title, sizeof(title), "%s  -  %dx%d", tr("Game"), g_frame_w, g_frame_h);
    else snprintf(title, sizeof(title), "%s", tr("Game"));
    ui_dialog_draw_backdrop(window_w, window_h);
    place_window(0, window_w, window_h, &x, &y, &w, &h);
    ui_dialog_draw_frame(x, y, w, h);
    ui_kit_text(title, 14, x + 16, y + (TITLEBAR_HEIGHT - ui_kit_text_height(title, 14)) / 2, 235, 235, 235);
    ui_dialog_draw_close_button(x + w - 16 - CLOSE_SIZE, y + (TITLEBAR_HEIGHT - CLOSE_SIZE) / 2, CLOSE_SIZE);
    {
        int by = y + TITLEBAR_HEIGHT + (TOOLBAR_HEIGHT - BUTTON_HEIGHT) / 2;
        int stop_w = button_width(tr("Stop"));
        int restart_w = button_width(tr("Restart"));
        ui_kit_button(tr("Stop"), x + VIEW_MARGIN, by, stop_w, BUTTON_HEIGHT, 1, 1);
        ui_kit_button(tr("Restart"), x + VIEW_MARGIN + stop_w + 6, by, restart_w, BUTTON_HEIGHT, 1, 0);
    }
    upload_frame();
    layout_view(x, y, w, h, &vx, &vy, &vw, &vh);
    window_fill_rect(vx, vy, vw, vh, 0, 0, 0);
    window_set_clip_rect(vx, vy, vw, vh);
    if (g_texture != NULL) window_draw_texture(g_texture, vx, vy, vw, vh);
    else ui_kit_spinner(vx + vw / 2, vy + vh / 2, 14);
    window_clear_clip_rect();
}

void game_window_open(int game_width, int game_height) {
    g_game_w = game_width > 0 ? game_width : 1280;
    g_game_h = game_height > 0 ? game_height : 720;
    g_frame_w = 0;
    g_frame_h = 0;
    g_buttons_down = 0;
    g_last_x = -1;
    g_last_y = -1;
    g_close_requested = 0;
    g_restart_requested = 0;
    release_texture();
    ui_dialog_drag_reset(&g_drag);
    window_raw_keys_enable(1);
    g_open = 1;
    ui_windows_show(&g_window);
}

void game_window_close(void) {
    g_open = 0;
    window_raw_keys_enable(0);
    release_texture();
}

int game_window_is_open(void) { return g_open; }
int game_window_close_requested(void) { return g_close_requested; }
int game_window_restart_requested(void) { return g_restart_requested; }
