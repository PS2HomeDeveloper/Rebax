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

#include "editor/ui/theme.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

#include "nodes/editor/node_editor_interface.h"
#include "editor/development/2d/development_2d.h"
#include "platform/common/window.h"
#include "formats/image_loader.h"
#include "rebax_sprite2d.h"

#define SPRITE_CACHE_MAX   32

typedef struct {
    char path[256];
    window_texture_t *tex;
    int width, height;
    int valid;
    int load_failed;
} sprite_cache_entry_t;

static sprite_cache_entry_t g_cache[SPRITE_CACHE_MAX];
static int g_cache_count = 0;

static sprite_cache_entry_t *sprite_cache_find(const char *path) {
    for (int i = 0; i < g_cache_count; i++) {
        if (g_cache[i].valid && strcmp(g_cache[i].path, path) == 0) return &g_cache[i];
    }
    return NULL;
}

static sprite_cache_entry_t *sprite_cache_load(const char *path, int raw_width, int raw_height, int raw_psm) {
    if (g_cache_count >= SPRITE_CACHE_MAX) return NULL;

    sprite_cache_entry_t *entry = &g_cache[g_cache_count];
    strncpy(entry->path, path, sizeof(entry->path) - 1);
    entry->path[sizeof(entry->path) - 1] = '\0';

    int w, h;
    unsigned char *pixels = image_loader_editor_load(path, &w, &h, raw_width, raw_height, raw_psm);

    if (pixels == NULL) {
        entry->valid = 1;
        entry->load_failed = 1;
        entry->tex = NULL;
        g_cache_count++;
        return entry;
    }

    entry->tex = window_create_texture(pixels, w, h);
    window_texture_set_nearest(entry->tex);
    entry->width = w;
    entry->height = h;
    entry->valid = 1;
    entry->load_failed = 0;
    free(pixels);

    g_cache_count++;
    return entry;
}

#define SPRITE2D_PROP_ROTATION  2
#define SPRITE2D_PROP_IMAGE     5
#define SPRITE2D_PROP_TINT      6
#define SPRITE2D_PROP_OPACITY   7
#define SPRITE2D_PROP_FLIP_X    8
#define SPRITE2D_PROP_FLIP_Y    9
#define SPRITE2D_PROP_SIZE_W    10
#define SPRITE2D_PROP_SIZE_H    11
#define SPRITE2D_PROP_REGION    12
#define SPRITE2D_PROP_FRAMES_H  17
#define SPRITE2D_PROP_CENTERED  20
#define SPRITE2D_PROP_VISIBLE   23
#define SPRITE2D_PROP_RAW_W     24
#define SPRITE2D_PROP_COUNT     27

typedef struct {
    float local_x, local_y;
    float half_w, half_h;
    int source[4];
    sprite_cache_entry_t *entry;
} sprite_layout_t;

static int sprite_layout(const node_property_value_t *values, sprite_layout_t *out) {
    const char *path = values[SPRITE2D_PROP_IMAGE].s;
    float width, height;
    int image_w = 32, image_h = 32;
    out->entry = NULL;
    if (path != NULL && path[0] != '\0') {
        sprite_cache_entry_t *entry = sprite_cache_find(path);
        if (entry == NULL) entry = sprite_cache_load(path, values[SPRITE2D_PROP_RAW_W].i, values[SPRITE2D_PROP_RAW_W + 1].i, values[SPRITE2D_PROP_RAW_W + 2].i);
        if (entry != NULL && !entry->load_failed && entry->tex != NULL) {
            out->entry = entry;
            image_w = entry->width;
            image_h = entry->height;
        }
    }
    sprite2d_source_rect(image_w, image_h, values[SPRITE2D_PROP_REGION].i, values[SPRITE2D_PROP_REGION + 1].i, values[SPRITE2D_PROP_REGION + 2].i,
                         values[SPRITE2D_PROP_REGION + 3].i, values[SPRITE2D_PROP_REGION + 4].i, values[SPRITE2D_PROP_FRAMES_H].i,
                         values[SPRITE2D_PROP_FRAMES_H + 1].i, values[SPRITE2D_PROP_FRAMES_H + 2].i, out->source);
    width = values[SPRITE2D_PROP_SIZE_W].f > 0.0f ? values[SPRITE2D_PROP_SIZE_W].f : (float)out->source[2];
    height = values[SPRITE2D_PROP_SIZE_H].f > 0.0f ? values[SPRITE2D_PROP_SIZE_H].f : (float)out->source[3];
    out->half_w = fabsf(width * values[3].f) * 0.5f;
    out->half_h = fabsf(height * values[4].f) * 0.5f;
    out->local_x = (values[SPRITE2D_PROP_CENTERED].i ? 0.0f : out->half_w) + values[SPRITE2D_PROP_CENTERED + 1].f * fabsf(values[3].f);
    out->local_y = (values[SPRITE2D_PROP_CENTERED].i ? 0.0f : out->half_h) + values[SPRITE2D_PROP_CENTERED + 2].f * fabsf(values[4].f);
    return 1;
}

void sprite2d_editor_draw(const node_property_value_t *values, int property_count,
                           int cam_x, int cam_y, int cam_w, int cam_h, int selected) {
    sprite_layout_t layout;
    float zoom = development_2d_get_zoom(), angle, cs, sn, cx, cy;
    int sx, sy, tint, opacity, draw_w, draw_h;
    (void)selected;
    if (property_count < SPRITE2D_PROP_COUNT || !values[SPRITE2D_PROP_VISIBLE].i) return;
    sprite_layout(values, &layout);
    if (layout.entry == NULL) return;
    development_2d_project(values[0].f, values[1].f, cam_x, cam_y, cam_w, cam_h, &sx, &sy);
    angle = values[SPRITE2D_PROP_ROTATION].f;
    cs = cosf(angle);
    sn = sinf(angle);
    cx = (float)sx + (layout.local_x * cs - layout.local_y * sn) * zoom;
    cy = (float)sy + (layout.local_x * sn + layout.local_y * cs) * zoom;
    draw_w = (int)(layout.half_w * 2.0f * zoom);
    draw_h = (int)(layout.half_h * 2.0f * zoom);
    if (draw_w < 1) draw_w = 1;
    if (draw_h < 1) draw_h = 1;
    tint = values[SPRITE2D_PROP_TINT].i;
    opacity = (int)(values[SPRITE2D_PROP_OPACITY].f * 255.0f);
    if (opacity < 0) opacity = 0;
    if (opacity > 255) opacity = 255;
    window_texture_set_modulate(layout.entry->tex, (unsigned char)((tint >> 16) & 255), (unsigned char)((tint >> 8) & 255), (unsigned char)(tint & 255));
    window_texture_set_alpha(layout.entry->tex, (unsigned char)opacity);
    window_draw_texture_region_flipped(layout.entry->tex, layout.source[0], layout.source[1], layout.source[2], layout.source[3],
                                       (int)cx - draw_w / 2, (int)cy - draw_h / 2, draw_w, draw_h,
                                       (double)angle * 180.0 / 3.14159265358979323846,
                                       values[SPRITE2D_PROP_FLIP_X].i != (values[3].f < 0.0f), values[SPRITE2D_PROP_FLIP_Y].i != (values[4].f < 0.0f));
    window_texture_set_modulate(layout.entry->tex, 255, 255, 255);
    window_texture_set_alpha(layout.entry->tex, 255);
}

float sprite2d_editor_hit(const node_property_value_t *values, int property_count,
                          int cam_x, int cam_y, int cam_w, int cam_h, float screen_x, float screen_y) {
    sprite_layout_t layout;
    float zoom = development_2d_get_zoom(), angle, cs, sn, dx, dy, local_x, local_y, half_w, half_h;
    int sx, sy;
    if (property_count < SPRITE2D_PROP_COUNT) return -1.0f;
    sprite_layout(values, &layout);
    development_2d_project(values[0].f, values[1].f, cam_x, cam_y, cam_w, cam_h, &sx, &sy);
    angle = values[SPRITE2D_PROP_ROTATION].f;
    cs = cosf(angle);
    sn = sinf(angle);
    dx = screen_x - (float)sx;
    dy = screen_y - (float)sy;
    local_x = (cs * dx + sn * dy) / zoom - layout.local_x;
    local_y = (-sn * dx + cs * dy) / zoom - layout.local_y;
    half_w = layout.half_w > 6.0f / zoom ? layout.half_w : 6.0f / zoom;
    half_h = layout.half_h > 6.0f / zoom ? layout.half_h : 6.0f / zoom;
    return fabsf(local_x) <= half_w && fabsf(local_y) <= half_h ? 0.0f : -1.0f;
}

/* @NODE_EDITOR type=NODE_TYPE_SPRITE_2D draw_2d=sprite2d_editor_draw hit_2d=sprite2d_editor_hit */
