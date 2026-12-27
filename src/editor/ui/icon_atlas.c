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

#include <stddef.h>
#define STB_IMAGE_IMPLEMENTATION
#include "stb/image.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "icon_atlas_pages.h"
#include "filesystem/resource_file.h"
#include "editor/ui/icon_atlas.h"
#include "platform/common/window.h"
#include "editor/ui/theme.h"

#define ATLAS_COLS 16
#define LARGE_CELL 64
#define SMALL_CELL 32
#define SMALL_LIMIT 40

static window_texture_t *g_large[ICON_ATLAS_PAGE_COUNT];
static window_texture_t *g_small[ICON_ATLAS_PAGE_COUNT];
static int g_initialized = 0;

static window_texture_t *load_page(const char *name, int expected) {
    int w = 0, h = 0, channels = 0;
    size_t data_size = 0;
    unsigned char *data = resource_file_read(name, &data_size);
    unsigned char *pixels = data
        ? stbi_load_from_memory(data, (int)data_size, &w, &h, &channels, 4)
        : NULL;
    free(data);
    if (pixels == NULL) return NULL;
    window_texture_t *tex = NULL;
    if (w == expected && h == expected) {
        tex = window_create_texture(pixels, w, h);
        if (tex != NULL) window_texture_set_linear(tex);
    }
    stbi_image_free(pixels);
    return tex;
}

int icon_atlas_init(void) {
    if (g_initialized) return 1;
    for (int page = 0; page < ICON_ATLAS_PAGE_COUNT; page++) {
        char name[128];
        snprintf(name, sizeof(name), "images/icons/%s.png", ICON_ATLAS_PAGE_NAMES[page]);
        g_large[page] = load_page(name, LARGE_CELL * ATLAS_COLS);
        snprintf(name, sizeof(name), "images/icons/%s_small.png", ICON_ATLAS_PAGE_NAMES[page]);
        g_small[page] = load_page(name, SMALL_CELL * ATLAS_COLS);
        if (g_large[page] == NULL || g_small[page] == NULL) {
            icon_atlas_shutdown();
            return 0;
        }
    }
    g_initialized = 1;
    return 1;
}

typedef struct {
    window_texture_t *tex;
    int sx, sy, cell;
} icon_source_t;

static void tint_for_page(window_texture_t *tex, int icon_id) {
    int page = ICON_ATLAS_ICON_PAGE[icon_id];
    if (strcmp(ICON_ATLAS_PAGE_NAMES[page], "files") == 0) window_texture_set_modulate(tex, 255, 255, 255);
    else window_texture_set_modulate(tex, UI_COLOR_ICON.r, UI_COLOR_ICON.g, UI_COLOR_ICON.b);
}

static int resolve_icon(int icon_id, int size, icon_source_t *out) {
    if (icon_id < 0 || icon_id >= ICON_ATLAS_ICON_COUNT) return 0;
    int page = ICON_ATLAS_ICON_PAGE[icon_id];
    int slot = ICON_ATLAS_ICON_SLOT[icon_id];
    if (page >= ICON_ATLAS_PAGE_COUNT) return 0;
    int use_small = (float)size * window_get_render_scale() <= (float)SMALL_LIMIT;
    out->cell = use_small ? SMALL_CELL : LARGE_CELL;
    out->tex = use_small ? g_small[page] : g_large[page];
    out->sx = (slot % ATLAS_COLS) * out->cell;
    out->sy = (slot / ATLAS_COLS) * out->cell;
    return out->tex != NULL;
}

void icon_atlas_draw(int icon_id, int x, int y, int size) {
    icon_source_t src;
    if (!g_initialized || !resolve_icon(icon_id, size, &src)) return;
    tint_for_page(src.tex, icon_id);
    window_draw_texture_region(src.tex, src.sx, src.sy, src.cell, src.cell, x, y, size, size);
}

void icon_atlas_draw_rotated(int icon_id, int x, int y, int size, double angle_degrees) {
    icon_source_t src;
    if (!g_initialized || !resolve_icon(icon_id, size, &src)) return;
    tint_for_page(src.tex, icon_id);
    window_draw_texture_region_rotated(src.tex, src.sx, src.sy, src.cell, src.cell,
                                       x, y, size, size, angle_degrees);
}

void icon_atlas_draw_tinted(int icon_id, int x, int y, int size,
                            unsigned char r, unsigned char g, unsigned char b) {
    icon_source_t src;
    if (!g_initialized || !resolve_icon(icon_id, size, &src)) return;
    window_draw_texture_region_tinted(src.tex, src.sx, src.sy, src.cell, src.cell,
                                      x, y, size, size, r, g, b);
}

void icon_atlas_shutdown(void) {
    for (int page = 0; page < ICON_ATLAS_PAGE_COUNT; page++) {
        if (g_large[page] != NULL) {
            window_destroy_texture(g_large[page]);
            g_large[page] = NULL;
        }
        if (g_small[page] != NULL) {
            window_destroy_texture(g_small[page]);
            g_small[page] = NULL;
        }
    }
    g_initialized = 0;
}
