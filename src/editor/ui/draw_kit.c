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

#include "core/i18n.h"
#include "editor/ui/theme.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "editor/ui/draw_kit.h"
#include "editor/ui/base.h"
#include "editor/ui/font.h"
#include "editor/ui/shape_provider.h"
#include "platform/common/window.h"

#define TEXT_CACHE 160
#define SHAPE_CACHE 48

typedef struct {
    char text[200];
    int size;
    int used;
    window_texture_t *tex;
    int w, h;
} text_entry_t;

typedef struct {
    int w, h, radius, r, g, b, ring;
    int used;
    window_texture_t *tex;
} shape_entry_t;

static text_entry_t g_text[TEXT_CACHE];
static int g_text_next = 0;
static shape_entry_t g_shape[SHAPE_CACHE];
static int g_shape_next = 0;

static text_entry_t *text_entry(const char *text, int size) {
    text = tr(text);
    for (int i = 0; i < TEXT_CACHE; i++)
        if (g_text[i].used && g_text[i].size == size && strcmp(g_text[i].text, text) == 0) return &g_text[i];
    text_entry_t *e = &g_text[g_text_next];
    g_text_next = (g_text_next + 1) % TEXT_CACHE;
    if (e->tex) window_destroy_texture(e->tex);
    memset(e, 0, sizeof(*e));
    snprintf(e->text, sizeof(e->text), "%s", text);
    e->size = size;
    e->used = 1;
    e->tex = ui_make_text_texture(text, FONT_WEIGHT_REGULAR, size, &e->w, &e->h);
    return e;
}

int ui_kit_text_width(const char *text, int size) {
    if (!text || !text[0]) return 0;
    return text_entry(text, size)->w;
}

int ui_kit_text_height(const char *text, int size) {
    if (!text || !text[0]) return 0;
    return text_entry(text, size)->h;
}

void ui_kit_text(const char *text, int size, int x, int y, int r, int g, int b) {
    if (!text || !text[0]) return;
    text_entry_t *e = text_entry(text, size);
    if (e->tex) window_draw_texture_tinted(e->tex, x, y, e->w, e->h, (unsigned char)r, (unsigned char)g, (unsigned char)b);
}

static window_texture_t *shape_texture(int w, int h, int radius, int r, int g, int b, int ring) {
    for (int i = 0; i < SHAPE_CACHE; i++) {
        shape_entry_t *s = &g_shape[i];
        if (s->used && s->w == w && s->h == h && s->radius == radius && s->r == r && s->g == g && s->b == b && s->ring == ring) return s->tex;
    }
    shape_entry_t *s = &g_shape[g_shape_next];
    g_shape_next = (g_shape_next + 1) % SHAPE_CACHE;
    if (s->tex) window_destroy_texture(s->tex);
    memset(s, 0, sizeof(*s));
    s->w = w; s->h = h; s->radius = radius; s->r = r; s->g = g; s->b = b; s->ring = ring; s->used = 1;
    shape_image_t outer = shape_provider_render_rect(w, h, radius, (unsigned char)r, (unsigned char)g, (unsigned char)b);
    if (!outer.pixels) return NULL;
    if (ring && w > 4 && h > 4) {
        int bp = shape_provider_to_px(1);
        shape_image_t inner = shape_provider_render_rect_px(outer.px_w - bp * 2, outer.px_h - bp * 2,
                                (double)(radius > 1 ? radius - 1 : 0) * shape_provider_get_scale(), UI_RGB(UI_COLOR_BACKDROP));
        if (inner.pixels) {
            for (int y = 0; y < inner.px_h; y++)
                for (int x = 0; x < inner.px_w; x++) {
                    unsigned char *dst = outer.pixels + ((y + bp) * outer.px_w + (x + bp)) * 4;
                    unsigned char a = inner.pixels[(y * inner.px_w + x) * 4 + 3];
                    dst[3] = (unsigned char)(dst[3] > a ? dst[3] - a : 0);
                }
            shape_provider_free_image(&inner);
        }
    }
    s->tex = window_create_texture(outer.pixels, outer.px_w, outer.px_h);
    shape_provider_free_image(&outer);
    return s->tex;
}

void ui_kit_rect(int x, int y, int w, int h, int radius, int r, int g, int b) {
    if (w <= 0 || h <= 0) return;
    window_texture_t *t = shape_texture(w, h, radius, r, g, b, 0);
    if (t) window_draw_texture(t, x, y, w, h);
}

void ui_kit_outline(int x, int y, int w, int h, int radius, int r, int g, int b) {
    if (w <= 4 || h <= 4) return;
    window_texture_t *t = shape_texture(w, h, radius, r, g, b, 1);
    if (t) window_draw_texture(t, x, y, w, h);
}

void ui_kit_fill_corners(int x, int y, int w, int h, int radius, int round_top, int round_bottom,
                         int r, int g, int b, int a) {
    if (w <= 0 || h <= 0) return;
    if (radius * 2 > w) radius = w / 2;
    if (radius * 2 > h) radius = h / 2;
    if (radius < 0) radius = 0;
    int top = round_top ? radius : 0;
    int bottom = round_bottom ? radius : 0;
    for (int i = 0; i < top; i++) {
        double dy = radius - i - 0.5;
        int inset = radius - (int)(sqrt((double)radius * radius - dy * dy) + 0.5);
        if (a >= 255) window_fill_rect(x + inset, y + i, w - inset * 2, 1, (unsigned char)r, (unsigned char)g, (unsigned char)b);
        else window_fill_rect_alpha(x + inset, y + i, w - inset * 2, 1, (unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a);
    }
    for (int i = 0; i < bottom; i++) {
        double dy = radius - i - 0.5;
        int inset = radius - (int)(sqrt((double)radius * radius - dy * dy) + 0.5);
        if (a >= 255) window_fill_rect(x + inset, y + h - 1 - i, w - inset * 2, 1, (unsigned char)r, (unsigned char)g, (unsigned char)b);
        else window_fill_rect_alpha(x + inset, y + h - 1 - i, w - inset * 2, 1, (unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a);
    }
    int mid_h = h - top - bottom;
    if (mid_h <= 0) return;
    if (a >= 255) window_fill_rect(x, y + top, w, mid_h, (unsigned char)r, (unsigned char)g, (unsigned char)b);
    else window_fill_rect_alpha(x, y + top, w, mid_h, (unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a);
}

void ui_kit_round_box(int x, int y, int w, int h, int radius,
                      int fill_r, int fill_g, int fill_b, int border_r, int border_g, int border_b) {
    ui_kit_fill_corners(x, y, w, h, radius, 1, 1, border_r, border_g, border_b, 255);
    ui_kit_fill_corners(x + 1, y + 1, w - 2, h - 2, radius > 1 ? radius - 1 : 0, 1, 1, fill_r, fill_g, fill_b, 255);
}

void ui_kit_mask_bottom_corners(int x, int y, int w, int h, int radius) {
    if (radius * 2 > w) radius = w / 2;
    if (radius * 2 > h) radius = h / 2;
    for (int j = 0; j < radius; j++) {
        double dy = radius - j - 0.5;
        int outer = radius - (int)(sqrt((double)radius * radius - dy * dy) + 0.5);
        int row = y + h - 1 - j;
        int inner_edge;
        if (j == 0) inner_edge = (w - 2 * outer) / 2 + outer;
        else {
            int ri = radius - 1;
            double dyi = ri - (j - 1) - 0.5;
            int ii = ri - (int)(sqrt((double)ri * ri - dyi * dyi) + 0.5);
            inner_edge = 1 + ii;
        }
        if (outer > 0) {
            window_fill_rect(x, row, outer, 1, UI_RGB(UI_COLOR_BLACK_MUTED));
            window_fill_rect(x + w - outer, row, outer, 1, UI_RGB(UI_COLOR_BLACK_MUTED));
        }
        if (inner_edge > outer) {
            window_fill_rect(x + outer, row, inner_edge - outer, 1, UI_RGB(UI_COLOR_SURFACE_BORDER));
            window_fill_rect(x + w - inner_edge, row, inner_edge - outer, 1, UI_RGB(UI_COLOR_SURFACE_BORDER));
        }
    }
}

float ui_kit_approach(float current, float target, float per_second) {
    float dt = window_get_delta_time();
    if (dt > 0.05f) dt = 0.05f;
    float step = per_second * dt;
    if (current < target) { current += step; if (current > target) current = target; }
    else if (current > target) { current -= step; if (current < target) current = target; }
    return current;
}

void ui_kit_button(const char *text, int x, int y, int w, int h, int enabled, int primary) {
    int hover = enabled && ui_kit_hover(x, y, w, h);
    int pressed = hover && window_mouse_left_down();
    int fr, fg, fb, br, bg, bb;
    if (!enabled) { fr = 0x23; fg = 0x24; fb = 0x29; br = 0x2C; bg = 0x2E; bb = 0x34; }
    else if (primary) {
        const ui_color_t *c = pressed ? &UI_COLOR_HOVER_BLUE : (hover ? &UI_COLOR_ACCENT_BRIGHT : &UI_COLOR_BUTTON_BLUE);
        fr = c->r; fg = c->g; fb = c->b;
        br = hover ? UI_COLOR_ACCENT_BRIGHT.r : UI_COLOR_HOVER_BLUE.r;
        bg = hover ? UI_COLOR_ACCENT_BRIGHT.g : UI_COLOR_HOVER_BLUE.g;
        bb = hover ? UI_COLOR_ACCENT_BRIGHT.b : UI_COLOR_HOVER_BLUE.b;
        if (hover && !pressed) { fr = 0x2A; fg = 0xA8; fb = 0x9F; }
    } else {
        fr = pressed ? 0x25 : (hover ? 0x3A : 0x2E); fg = pressed ? 0x26 : (hover ? 0x3C : 0x30); fb = pressed ? 0x2B : (hover ? 0x44 : 0x37);
        br = hover ? 0x5C : 0x40; bg = hover ? 0x60 : 0x43; bb = hover ? 0x6B : 0x4B;
    }
    ui_kit_round_box(x, y, w, h, 6, fr, fg, fb, br, bg, bb);
    int tw = ui_kit_text_width(text, 14), th = ui_kit_text_height(text, 14);
    int c = enabled ? (primary ? 255 : 232) : 110;
    ui_kit_text(text, 14, x + (w - tw) / 2, y + (h - th) / 2, c, c, c);
}

static int utf8_prev_boundary(const char *text, int index) {
    if (index <= 0) return 0;
    index--;
    while (index > 0 && ((unsigned char)text[index] & 0xC0) == 0x80) index--;
    return index;
}

void ui_kit_fit_text_weight(const char *text, int weight, int size, int max_w, char *out, int out_size) {
    char probe[512];
    int n;
    if (out_size <= 0) return;
    out[0] = '\0';
    if (text == NULL) return;
    if (font_measure_text(text, (font_weight_t)weight, size) <= max_w) {
        snprintf(out, (size_t)out_size, "%s", text);
        return;
    }
    n = (int)strlen(text);
    if (n > (int)sizeof(probe) - 4) n = utf8_prev_boundary(text, (int)sizeof(probe) - 4);
    while (n > 0) {
        memcpy(probe, text, (size_t)n);
        memcpy(probe + n, "...", 4);
        if (font_measure_text(probe, (font_weight_t)weight, size) <= max_w) break;
        n = utf8_prev_boundary(text, n);
    }
    if (n > out_size - 4) n = utf8_prev_boundary(text, out_size - 4);
    if (n < 0) n = 0;
    memcpy(out, text, (size_t)n);
    memcpy(out + n, "...", 4);
}

void ui_kit_fit_text(const char *text, int size, int max_w, char *out, int out_size) {
    ui_kit_fit_text_weight(text, FONT_WEIGHT_REGULAR, size, max_w, out, out_size);
}

int ui_kit_hover(int x, int y, int w, int h) {
    return ui_point_in_rect(window_mouse_x(), window_mouse_y(), x, y, w, h);
}

int ui_kit_clicked(int x, int y, int w, int h) {
    return window_mouse_left_just_pressed() && ui_kit_hover(x, y, w, h);
}

void ui_kit_shutdown(void) {
    for (int i = 0; i < TEXT_CACHE; i++) { if (g_text[i].tex) window_destroy_texture(g_text[i].tex); memset(&g_text[i], 0, sizeof(g_text[i])); }
    for (int i = 0; i < SHAPE_CACHE; i++) { if (g_shape[i].tex) window_destroy_texture(g_shape[i].tex); memset(&g_shape[i], 0, sizeof(g_shape[i])); }
}
