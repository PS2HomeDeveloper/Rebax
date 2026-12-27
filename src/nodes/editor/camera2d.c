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

#include "editor/ui/theme.h"
#include "editor/ui/vector_draw.h"
#include "nodes/editor/node_editor_interface.h"
#include "nodes/editor/camera2d.h"
#include "editor/development/2d/development_2d.h"
#include "project/current_project.h"

#define CAMERA2D_PROP_ZOOM  5
#define CAMERA2D_PROP_COUNT 7
#define CAMERA2D_HIT_MOUSE  10.0f
#define CAMERA2D_HIT_TOUCH  16.0f

static void camera2d_frame_rect(float world_x, float world_y, float camera_zoom, int cam_x, int cam_y, int cam_w, int cam_h,
                                float *left, float *top, float *width, float *height) {
    const project_settings_t *settings = current_project_get_settings();
    float reference_width = settings != NULL ? (float)settings->display_width : 640.0f;
    float reference_height = settings != NULL ? (float)settings->display_height : 448.0f;
    float zoom = development_2d_get_zoom();
    int sx, sy;
    if (camera_zoom < 0.01f) camera_zoom = 1.0f;
    *width = reference_width * zoom / camera_zoom;
    *height = reference_height * zoom / camera_zoom;
    development_2d_project(world_x, world_y, cam_x, cam_y, cam_w, cam_h, &sx, &sy);
    *left = (float)sx - *width * 0.5f;
    *top = (float)sy - *height * 0.5f;
}

void camera2d_editor_frame(float world_x, float world_y, float camera_zoom, int cam_x, int cam_y, int cam_w, int cam_h, int highlighted) {
    float left, top, width, height;
    int r = highlighted ? 255 : 232, g = highlighted ? 190 : 182, b = highlighted ? 60 : 74;
    camera2d_frame_rect(world_x, world_y, camera_zoom, cam_x, cam_y, cam_w, cam_h, &left, &top, &width, &height);
    vd_begin();
    vd_line(left, top, left + width, top, 2.0f, r, g, b, 1.0f);
    vd_line(left + width, top, left + width, top + height, 2.0f, r, g, b, 1.0f);
    vd_line(left + width, top + height, left, top + height, 2.0f, r, g, b, 1.0f);
    vd_line(left, top + height, left, top, 2.0f, r, g, b, 1.0f);
    vd_end();
}

void camera2d_editor_draw(const node_property_value_t *values, int property_count,
                          int cam_x, int cam_y, int cam_w, int cam_h, int selected) {
    if (property_count < CAMERA2D_PROP_COUNT) return;
    camera2d_editor_frame(values[0].f, values[1].f, values[CAMERA2D_PROP_ZOOM].f, cam_x, cam_y, cam_w, cam_h, selected);
}

float camera2d_editor_hit(const node_property_value_t *values, int property_count,
                          int cam_x, int cam_y, int cam_w, int cam_h, float screen_x, float screen_y) {
    float left, top, width, height, reach, inside_x, inside_y;
    if (property_count < CAMERA2D_PROP_COUNT) return -1.0f;
    camera2d_frame_rect(values[0].f, values[1].f, values[CAMERA2D_PROP_ZOOM].f, cam_x, cam_y, cam_w, cam_h, &left, &top, &width, &height);
    reach = CAMERA2D_HIT_MOUSE;
    if (screen_x < left - reach || screen_x > left + width + reach || screen_y < top - reach || screen_y > top + height + reach) return -1.0f;
    inside_x = fminf(screen_x - left, left + width - screen_x);
    inside_y = fminf(screen_y - top, top + height - screen_y);
    return fabsf(fminf(inside_x, inside_y)) <= reach ? 0.0f : -1.0f;
}

/* @NODE_EDITOR type=NODE_TYPE_CAMERA_2D draw_2d=camera2d_editor_draw hit_2d=camera2d_editor_hit */
