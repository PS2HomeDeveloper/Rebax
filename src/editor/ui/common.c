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
#include <string.h>
#include <ctype.h>

#include "editor/ui/common.h"
#include "app/i18n.h"

window_texture_t *ui_make_text_texture(const char *text, font_weight_t weight,
                                        int pixel_size, int *out_w, int *out_h) {
    font_text_image_t img = font_render_text(tr(text), weight, pixel_size);
    window_texture_t *tex = NULL;
    if (img.pixels != NULL) {
        tex = window_create_text_texture(img.pixels, img.px_w, img.px_h);
        *out_w = img.width;
        *out_h = img.height;
        font_free_text_image(&img);
    }
    return tex;
}

void ui_dim_alpha(shape_image_t *img, double factor) {
    if (img->pixels == NULL) return;
    int count = img->px_w * img->px_h;
    for (int i = 0; i < count; i++) {
        unsigned char *a = &img->pixels[i * 4 + 3];
        *a = (unsigned char)((double)(*a) * factor);
    }
}

void ui_center_rect(int window_w, int window_h, int w, int h, int *out_x, int *out_y) {
    *out_x = (window_w - w) / 2;
    *out_y = (window_h - h) / 2;
}

int ui_point_in_rect(int px, int py, int x, int y, int w, int h) {
    return px >= x && px < x + w && py >= y && py < y + h;
}

int ui_text_contains_ci(const char *text, const char *needle) {
    if (needle[0] == '\0') return 1;
    size_t needle_len = strlen(needle);
    size_t text_len = strlen(text);
    if (needle_len > text_len) return 0;
    for (size_t i = 0; i + needle_len <= text_len; i++) {
        size_t j = 0;
        while (j < needle_len &&
               tolower((unsigned char)text[i + j]) == tolower((unsigned char)needle[j])) {
            j++;
        }
        if (j == needle_len) return 1;
    }
    return 0;
}

int ui_utf8_prev_boundary(const char *text, int index) {
    if (index <= 0) return 0;
    index--;
    while (index > 0 && ((unsigned char)text[index] & 0xC0) == 0x80) index--;
    return index;
}
