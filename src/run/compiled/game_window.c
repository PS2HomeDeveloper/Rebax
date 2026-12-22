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
#include "editor/ui/run_window.h"
#include "core/i18n.h"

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
static int g_last_serial;
static int g_frame_count;
static float g_fps_time;
static float g_fps;

static void release_texture(void) {
    window_destroy_texture(g_texture);
    g_texture = NULL;
    g_texture_w = 0;
    g_texture_h = 0;
}

static int clamp(int value, int low, int high) {
    return value < low ? low : (value > high ? high : value);
}

static void content_size(int *width, int *height) {
    *width = g_frame_w > 0 ? g_frame_w : g_game_w;
    *height = g_frame_h > 0 ? g_frame_h : g_game_h;
}

static int toolbar_fill(run_window_button_t *buttons) {
    buttons[0].label = g_finished ? tr("Close") : tr("Stop");
    buttons[0].enabled = 1;
    buttons[1].label = tr("Restart");
    buttons[1].enabled = 1;
    return 2;
}

static void button_clicked(int index) {
    if (index == 0) g_close_requested = 1;
    else if (index == 1) g_restart_requested = 1;
}

static void closed(void) {
    g_close_requested = 1;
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

static void frame_update(const run_window_view_t *view) {
    int fw, fh, gx, gy, scancode, down;
    content_size(&fw, &fh);
    gx = clamp((int)((long long)(window_mouse_x() - view->view_x) * fw / view->view_w), 0, fw - 1);
    gy = clamp((int)((long long)(window_mouse_y() - view->view_y) * fh / view->view_h), 0, fh - 1);
    if ((view->inside || g_buttons_down != 0) && (gx != g_last_x || gy != g_last_y)) {
        android_embed_input(EMBED_INPUT_MOVE, gx, gy, 0);
        g_last_x = gx;
        g_last_y = gy;
    }
    forward_button(0, 1, window_mouse_left_down(), gx, gy, view->inside);
    forward_button(1, 2, window_mouse_middle_down(), gx, gy, view->inside);
    forward_button(2, 3, window_mouse_right_down(), gx, gy, view->inside);
    if (view->inside && window_mouse_wheel_delta() != 0) {
        android_embed_input(EMBED_INPUT_WHEEL, window_mouse_wheel_delta(), 0, 0);
    }
    while (window_raw_key_next(&scancode, &down)) {
        android_embed_input(down ? EMBED_INPUT_KEY_DOWN : EMBED_INPUT_KEY_UP, scancode, 0, 0);
    }
}

static void upload_frame(void) {
    const void *pixels = NULL;
    int width = 0, height = 0, pitch = 0;
    int serial = android_embed_frame(&pixels, &width, &height, &pitch);
    if (serial == 0 || width <= 0 || height <= 0) return;
    if (serial != g_last_serial) {
        g_last_serial = serial;
        g_frame_count++;
    }
    g_fps_time += window_get_delta_time();
    if (g_fps_time >= 0.5f) {
        g_fps = (float)g_frame_count / g_fps_time;
        g_frame_count = 0;
        g_fps_time = 0.0f;
    }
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

static void draw_content(const run_window_view_t *view) {
    upload_frame();
    if (g_texture != NULL) {
        window_draw_texture(g_texture, view->view_x, view->view_y, view->view_w, view->view_h);
    } else {
        const char *wait_text = g_finished ? tr("The game finished. Close this window when you are done.") : tr("Starting the game...");
        if (!g_finished) ui_kit_spinner(view->panel_x + view->panel_w / 2, view->panel_y + view->panel_h / 2 - 12, 14);
        ui_kit_text(wait_text, 13, view->panel_x + (view->panel_w - ui_kit_text_width(wait_text, 13)) / 2,
                    view->panel_y + view->panel_h / 2 + 18, 170, 170, 170);
    }
}

static const char *overlay_label(void) {
    static char line[48];
    int fw, fh;
    content_size(&fw, &fh);
    snprintf(line, sizeof(line), "%dx%d", fw, fh);
    return line;
}

static float overlay_fps(void) {
    return g_finished ? 0.0f : g_fps;
}

static const run_window_source_t g_source = {
    content_size, NULL, toolbar_fill, button_clicked, closed,
    frame_update, draw_content, NULL, overlay_label, overlay_fps
};

void game_window_open(int game_width, int game_height) {
    g_game_w = game_width > 0 ? game_width : 1280;
    g_game_h = game_height > 0 ? game_height : 720;
    g_frame_w = 0;
    g_frame_h = 0;
    g_buttons_down = 0;
    g_last_x = -1;
    g_last_y = -1;
    g_last_serial = 0;
    g_frame_count = 0;
    g_fps_time = 0.0f;
    g_fps = 0.0f;
    g_close_requested = 0;
    g_restart_requested = 0;
    g_finished = 0;
    release_texture();
    window_raw_keys_enable(1);
    run_window_open(&g_source);
}

void game_window_close(void) {
    run_window_close();
    window_raw_keys_enable(0);
    release_texture();
}

void game_window_set_finished(int finished) { g_finished = finished; }
int game_window_is_open(void) { return run_window_is_open(); }
int game_window_close_requested(void) { return g_close_requested; }
int game_window_restart_requested(void) { return g_restart_requested; }
