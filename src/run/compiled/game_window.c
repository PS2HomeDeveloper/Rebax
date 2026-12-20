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
#include "editor/ui/run_window.h"
#include "core/i18n.h"

static int g_open;
static int g_close_requested;
static int g_restart_requested;
static int g_finished;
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
    run_window_place(&g_drag, interactive, window_w, window_h, g_game_w, g_game_h, x, y, w, h);
}

static void layout_view(int x, int y, int w, int h, int *vx, int *vy, int *vw, int *vh) {
    int fw = g_frame_w > 0 ? g_frame_w : g_game_w;
    int fh = g_frame_h > 0 ? g_frame_h : g_game_h;
    run_window_layout_view(x, y, w, h, fw, fh, 0, vx, vy, vw, vh);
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

static void toolbar_fill(run_window_button_t *buttons) {
    buttons[0].label = g_finished ? tr("Close") : tr("Stop");
    buttons[0].enabled = 1;
    buttons[0].primary = 1;
    buttons[1].label = tr("Restart");
    buttons[1].enabled = 1;
    buttons[1].primary = 0;
}

static void window_update(int window_w, int window_h) {
    int x, y, w, h, vx, vy, vw, vh, gx, gy, inside;
    int scancode, down;
    if (!g_open) return;
    place_window(1, window_w, window_h, &x, &y, &w, &h);
    if (run_window_close_hit(x, y, w)) {
        g_close_requested = 1;
        return;
    }
    {
        run_window_button_t buttons[2];
        int clicked;
        toolbar_fill(buttons);
        clicked = run_window_button_clicked(buttons, 2, x, y);
        if (clicked == 0) {
            g_close_requested = 1;
            return;
        }
        if (clicked == 1) {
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
    if (g_finished) snprintf(title, sizeof(title), "%s  -  %s", tr("Game"), tr("Finished"));
    else if (g_frame_w > 0) snprintf(title, sizeof(title), "%s  -  %dx%d", tr("Game"), g_frame_w, g_frame_h);
    else snprintf(title, sizeof(title), "%s", tr("Game"));
    place_window(0, window_w, window_h, &x, &y, &w, &h);
    run_window_draw_frame(window_w, window_h, x, y, w, h, title);
    {
        run_window_button_t buttons[2];
        toolbar_fill(buttons);
        run_window_draw_buttons(buttons, 2, x, y);
    }
    upload_frame();
    layout_view(x, y, w, h, &vx, &vy, &vw, &vh);
    window_fill_rect(vx, vy, vw, vh, 0, 0, 0);
    window_set_clip_rect(vx, vy, vw, vh);
    if (g_texture != NULL) window_draw_texture(g_texture, vx, vy, vw, vh);
    else {
        const char *wait_text = g_finished ? tr("The game finished. Close this window when you are done.") : tr("Starting the game...");
        if (!g_finished) ui_kit_spinner(vx + vw / 2, vy + vh / 2 - 12, 14);
        ui_kit_text(wait_text, 13, vx + (vw - ui_kit_text_width(wait_text, 13)) / 2, vy + vh / 2 + 18, 170, 170, 170);
    }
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
    g_finished = 0;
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

void game_window_set_finished(int finished) { g_finished = finished; }
int game_window_is_open(void) { return g_open; }
int game_window_close_requested(void) { return g_close_requested; }
int game_window_restart_requested(void) { return g_restart_requested; }
