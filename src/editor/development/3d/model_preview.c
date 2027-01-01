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


#include <math.h>
#include <stdio.h>
#include <string.h>

#include "editor/core/output_log.h"
#include "editor/core/workspace.h"
#include "editor/development/3d/development_3d.h"
#include "editor/development/3d/model_preview.h"
#include "editor/ui/dialog.h"
#include "editor/ui/kit.h"
#include "editor/ui/theme.h"
#include "filesystem/path_utils.h"
#include "formats/model_loader.h"
#include "platform/common/window.h"
#include "rebax_shape3d.h"

#define BAR_H 40
#define BAR_MARGIN 12
#define CLOSE_SIZE 28
#define MODEL_COLOR 0xB4B8C0

static char g_path[1024];
static char g_name[256];
static int g_active = 0;
static int g_vertices = 0;
static int g_triangles = 0;

static void measure(const model_data_t *model, float center[3], float *radius) {
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, r = 0.0f;
    int i, k;
    for (i = 0; i < model->vertex_count; i++)
        for (k = 0; k < 3; k++) {
            float v = model->vertices[i * 3 + k];
            if (v < lo[k]) lo[k] = v;
            if (v > hi[k]) hi[k] = v;
        }
    for (k = 0; k < 3; k++) center[k] = (lo[k] + hi[k]) * 0.5f;
    for (i = 0; i < model->vertex_count; i++) {
        float dx = model->vertices[i * 3] - center[0], dy = model->vertices[i * 3 + 1] - center[1], dz = model->vertices[i * 3 + 2] - center[2];
        float d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d > r) r = d;
    }
    *radius = r;
}

void model_preview_open(const char *path) {
    const model_data_t *model;
    float center[3] = { 0.0f, 0.0f, 0.0f }, radius = 1.0f;
    char message[400];
    if (path == NULL) return;
    model_loader_clear_cache();
    model = model_loader_get(path);
    if (model == NULL || model->vertex_count <= 0) {
        snprintf(message, sizeof(message), "The model %s could not be opened", path_utils_basename(path));
        output_log_error(message);
        return;
    }
    snprintf(g_path, sizeof(g_path), "%s", path);
    path_utils_basename_copy(path, g_name, sizeof(g_name));
    g_vertices = model->vertex_count;
    g_triangles = model->triangle_count;
    measure(model, center, &radius);
    g_active = 1;
    editor_workspace_set_camera_mode(EDITOR_CAMERA_MODE_3D);
    development_3d_frame(center, radius);
}

void model_preview_close(void) { g_active = 0; }

int model_preview_is_active(void) { return g_active; }

static void close_rect(int x, int y, int w, int *cx, int *cy) {
    (void)y;
    *cx = x + w - BAR_MARGIN - CLOSE_SIZE;
    *cy = y + BAR_MARGIN + (BAR_H - CLOSE_SIZE) / 2;
}

int model_preview_update(int x, int y, int w, int h) {
    int cx, cy;
    (void)h;
    if (!g_active || !window_mouse_left_just_pressed()) return 0;
    close_rect(x, y, w, &cx, &cy);
    if (ui_dialog_close_button_hit(window_mouse_x(), window_mouse_y(), cx, cy, CLOSE_SIZE)) {
        g_active = 0;
        return 1;
    }
    return 0;
}

void model_preview_draw(const shape_draw_camera_t *camera, int x, int y, int w, int h) {
    static const float identity[9] = { 0, 0, 0, 0, 0, 0, 1, 1, 1 };
    shape_draw_params_t params;
    char text[400], fitted[400];
    int cx, cy, bar_w;
    (void)h;
    if (!g_active) return;
    memset(&params, 0, sizeof(params));
    params.shape = SHAPE3D_IMPORT;
    params.model_path = g_path;
    params.transform = identity;
    params.color = MODEL_COLOR;
    params.tile_x = 1.0f;
    params.tile_y = 1.0f;
    shape_draw_mesh(camera, &params);

    bar_w = w - BAR_MARGIN * 2;
    ui_kit_round_box(x + BAR_MARGIN, y + BAR_MARGIN, bar_w, BAR_H, 8, UI_RGB(UI_COLOR_SURFACE_RAISED), UI_RGB(UI_COLOR_SURFACE_BORDER));
    snprintf(text, sizeof(text), "%s    %d triangles    %d points", g_name, g_triangles, g_vertices);
    ui_kit_fit_text(text, 14, bar_w - CLOSE_SIZE - 36, fitted, sizeof(fitted));
    ui_kit_text(fitted, 14, x + BAR_MARGIN + 14, y + BAR_MARGIN + (BAR_H - ui_kit_text_height("A", 14)) / 2, UI_RGB(UI_COLOR_TEXT_BRIGHT));
    close_rect(x, y, w, &cx, &cy);
    ui_dialog_draw_close_button(cx, cy, CLOSE_SIZE);
}
