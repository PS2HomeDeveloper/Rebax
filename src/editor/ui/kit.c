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

#include "app/i18n.h"
#include "editor/ui/theme.h"
#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "editor/ui/kit.h"
#include "editor/ui/common.h"
#include "editor/ui/font.h"
#include "editor/ui/shape_provider.h"
#include "platform/common/window.h"

#define TEXT_CACHE 160
#define CORNER_SETS 16

typedef struct {
    char text[200];
    int size;
    int used;
    window_texture_t *tex;
    int w, h;
} text_entry_t;

static text_entry_t g_text[TEXT_CACHE];
static int g_text_next = 0;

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

typedef struct {
    int px;
    window_texture_t *tex[3][4];
} corner_set_t;

enum { MASK_FILL, MASK_INVERSE, MASK_RING };

static corner_set_t g_corners[CORNER_SETS];
static int g_corner_next = 0;

static float mask_coverage(double dist) {
    double c = 0.5 - dist;
    if (c < 0.0) c = 0.0;
    if (c > 1.0) c = 1.0;
    return (float)c;
}

static window_texture_t *make_corner(int px, int kind, int corner) {
    unsigned char *pixels = (unsigned char *)malloc((size_t)px * (size_t)px * 4);
    window_texture_t *tex;
    int border = shape_provider_to_px(1);
    if (pixels == NULL) return NULL;
    for (int y = 0; y < px; y++) {
        for (int x = 0; x < px; x++) {
            int sx = (corner & 1) ? px - 1 - x : x;
            int sy = (corner & 2) ? px - 1 - y : y;
            double dx = (sx + 0.5) - px, dy = (sy + 0.5) - px;
            double d = sqrt(dx * dx + dy * dy);
            float outer = mask_coverage(d - px);
            float alpha;
            if (kind == MASK_FILL) alpha = outer;
            else if (kind == MASK_INVERSE) alpha = 1.0f - outer;
            else {
                float inner = mask_coverage(d - (px - border));
                alpha = outer - inner;
                if (alpha < 0.0f) alpha = 0.0f;
            }
            unsigned char *p = pixels + ((size_t)y * (size_t)px + (size_t)x) * 4;
            p[0] = p[1] = p[2] = 255;
            p[3] = (unsigned char)(alpha * 255.0f + 0.5f);
        }
    }
    tex = window_create_texture(pixels, px, px);
    free(pixels);
    return tex;
}

static corner_set_t *corner_set(int radius) {
    int px = shape_provider_to_px(radius);
    corner_set_t *set = NULL;
    for (int i = 0; i < CORNER_SETS; i++)
        if (g_corners[i].px == px) { set = &g_corners[i]; break; }
    if (set == NULL) {
        set = &g_corners[g_corner_next];
        g_corner_next = (g_corner_next + 1) % CORNER_SETS;
        for (int k = 0; k < 3; k++)
            for (int c = 0; c < 4; c++)
                if (set->tex[k][c]) window_destroy_texture(set->tex[k][c]);
        memset(set, 0, sizeof(*set));
        set->px = px;
    }
    return set;
}

static void draw_corner(int radius, int kind, int corner, int x, int y, int r, int g, int b, int a) {
    corner_set_t *set;
    window_texture_t *t;
    if (radius <= 0) return;
    set = corner_set(radius);
    t = set->tex[kind][corner];
    if (t == NULL) {
        t = make_corner(set->px, kind, corner);
        set->tex[kind][corner] = t;
    }
    if (t == NULL) return;
    if (a >= 255) window_draw_texture_tinted(t, x, y, radius, radius, (unsigned char)r, (unsigned char)g, (unsigned char)b);
    else window_draw_texture_tinted_alpha(t, x, y, radius, radius, (unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a);
}

static void flat(int x, int y, int w, int h, int r, int g, int b, int a) {
    if (w <= 0 || h <= 0) return;
    if (a >= 255) window_fill_rect(x, y, w, h, (unsigned char)r, (unsigned char)g, (unsigned char)b);
    else window_fill_rect_alpha(x, y, w, h, (unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a);
}

void ui_kit_fill_corners(int x, int y, int w, int h, int radius, int round_top, int round_bottom,
                         int r, int g, int b, int a) {
    int rt, rb;
    if (w <= 0 || h <= 0) return;
    if (radius * 2 > w) radius = w / 2;
    if (radius * 2 > h) radius = h / 2;
    if (radius < 0) radius = 0;
    rt = round_top ? radius : 0;
    rb = round_bottom ? radius : 0;
    if (rt > 0) {
        draw_corner(rt, MASK_FILL, 0, x, y, r, g, b, a);
        draw_corner(rt, MASK_FILL, 1, x + w - rt, y, r, g, b, a);
        flat(x + rt, y, w - rt * 2, rt, r, g, b, a);
    }
    if (rb > 0) {
        draw_corner(rb, MASK_FILL, 2, x, y + h - rb, r, g, b, a);
        draw_corner(rb, MASK_FILL, 3, x + w - rb, y + h - rb, r, g, b, a);
        flat(x + rb, y + h - rb, w - rb * 2, rb, r, g, b, a);
    }
    flat(x, y + rt, w, h - rt - rb, r, g, b, a);
}

void ui_kit_rect(int x, int y, int w, int h, int radius, int r, int g, int b) {
    ui_kit_fill_corners(x, y, w, h, radius, 1, 1, r, g, b, 255);
}

void ui_kit_circle(int x, int y, int diameter, int r, int g, int b) {
    if (diameter & 1) diameter++;
    ui_kit_fill_corners(x, y, diameter, diameter, diameter / 2, 1, 1, r, g, b, 255);
}

void ui_kit_outline(int x, int y, int w, int h, int radius, int r, int g, int b) {
    if (w <= 4 || h <= 4) return;
    if (radius * 2 > w) radius = w / 2;
    if (radius * 2 > h) radius = h / 2;
    if (radius < 1) {
        flat(x, y, w, 1, r, g, b, 255);
        flat(x, y + h - 1, w, 1, r, g, b, 255);
        flat(x, y + 1, 1, h - 2, r, g, b, 255);
        flat(x + w - 1, y + 1, 1, h - 2, r, g, b, 255);
        return;
    }
    draw_corner(radius, MASK_RING, 0, x, y, r, g, b, 255);
    draw_corner(radius, MASK_RING, 1, x + w - radius, y, r, g, b, 255);
    draw_corner(radius, MASK_RING, 2, x, y + h - radius, r, g, b, 255);
    draw_corner(radius, MASK_RING, 3, x + w - radius, y + h - radius, r, g, b, 255);
    flat(x + radius, y, w - radius * 2, 1, r, g, b, 255);
    flat(x + radius, y + h - 1, w - radius * 2, 1, r, g, b, 255);
    flat(x, y + radius, 1, h - radius * 2, r, g, b, 255);
    flat(x + w - 1, y + radius, 1, h - radius * 2, r, g, b, 255);
}

void ui_kit_round_box(int x, int y, int w, int h, int radius,
                      int fill_r, int fill_g, int fill_b, int border_r, int border_g, int border_b) {
    ui_kit_fill_corners(x, y, w, h, radius, 1, 1, border_r, border_g, border_b, 255);
    ui_kit_fill_corners(x + 1, y + 1, w - 2, h - 2, radius > 1 ? radius - 1 : 0, 1, 1, fill_r, fill_g, fill_b, 255);
}

void ui_kit_mask_bottom_corners(int x, int y, int w, int h, int radius) {
    if (radius * 2 > w) radius = w / 2;
    if (radius * 2 > h) radius = h / 2;
    if (radius <= 0) return;
    draw_corner(radius, MASK_INVERSE, 2, x, y + h - radius, UI_RGB(UI_COLOR_BLACK_MUTED), 255);
    draw_corner(radius, MASK_INVERSE, 3, x + w - radius, y + h - radius, UI_RGB(UI_COLOR_BLACK_MUTED), 255);
    draw_corner(radius, MASK_RING, 2, x, y + h - radius, UI_RGB(UI_COLOR_SURFACE_BORDER), 255);
    draw_corner(radius, MASK_RING, 3, x + w - radius, y + h - radius, UI_RGB(UI_COLOR_SURFACE_BORDER), 255);
}

float ui_kit_approach(float current, float target, float per_second) {
    float dt = window_get_delta_time();
    if (dt > 0.05f) dt = 0.05f;
    float step = per_second * dt;
    if (current < target) { current += step; if (current > target) current = target; }
    else if (current > target) { current -= step; if (current < target) current = target; }
    return current;
}

typedef struct { unsigned key; float value; unsigned frame; } button_anim_t;
static button_anim_t g_button_anim[96];
static unsigned g_anim_frame;

float ui_kit_anim_value(unsigned key, int target) {
    button_anim_t *slot = NULL, *oldest = &g_button_anim[0];
    unsigned now = window_ticks();
    for (int i = 0; i < 96; i++) {
        if (g_button_anim[i].key == key) { slot = &g_button_anim[i]; break; }
        if (g_button_anim[i].frame < oldest->frame) oldest = &g_button_anim[i];
    }
    if (slot == NULL) { slot = oldest; slot->key = key; slot->value = (float)target; }
    slot->frame = now;
    slot->value = ui_kit_approach(slot->value, (float)target, 9.0f);
    return slot->value;
}

ui_color_t ui_kit_blend(ui_color_t a, ui_color_t b, float t) {
    ui_color_t c;
    c.r = (unsigned char)(a.r + (b.r - a.r) * t);
    c.g = (unsigned char)(a.g + (b.g - a.g) * t);
    c.b = (unsigned char)(a.b + (b.b - a.b) * t);
    c.a = 0xFF;
    return c;
}

int ui_kit_button_width(const char *text) {
    int w = ui_kit_text_width(text, 14) + 32;
    return w < 64 ? 64 : w;
}

void ui_kit_button_styled(const char *text, int x, int y, int w, int h, int enabled, ui_button_style_t style) {
    int hover = enabled && ui_kit_hover(x, y, w, h);
    int pressed = hover && window_mouse_left_down();
    unsigned key = ((unsigned)x * 73856093u) ^ ((unsigned)y * 19349663u) ^ ((unsigned)w * 83492791u) ^ ((unsigned)h * 2654435761u) ^ ((unsigned)style * 0x9E3779B9u);
    float a = ui_kit_anim_value(key | 1u, hover);
    ui_color_t fill, border;
    ui_color_t text_color;
    (void)g_anim_frame;
    if (!enabled) {
        fill = UI_COLOR_SURFACE_PANEL;
        border = UI_COLOR_SURFACE_RAISED;
        text_color = UI_COLOR_TEXT_DISABLED;
    } else if (style == UI_BUTTON_PRIMARY) {
        ui_color_t lit = ui_kit_blend(UI_COLOR_BUTTON_BLUE, UI_COLOR_ACCENT_BRIGHT, 0.45f);
        fill = pressed ? UI_COLOR_HOVER_BLUE : ui_kit_blend(UI_COLOR_BUTTON_BLUE, lit, a);
        border = ui_kit_blend(UI_COLOR_HOVER_BLUE, UI_COLOR_ACCENT_BRIGHT, a);
        text_color = (ui_color_t){255, 255, 255, 255};
    } else if (style == UI_BUTTON_DANGER) {
        ui_color_t lit = ui_kit_blend(UI_COLOR_DANGER_BG, (ui_color_t){255, 255, 255, 255}, 0.22f);
        fill = pressed ? UI_COLOR_DANGER_BG : ui_kit_blend(UI_COLOR_DANGER_BG, lit, a);
        border = ui_kit_blend(UI_COLOR_DANGER_BG, lit, a);
        text_color = (ui_color_t){255, 255, 255, 255};
    } else {
        ui_color_t lit = UI_COLOR_SURFACE_BORDER;
        fill = pressed ? UI_COLOR_SURFACE_RAISED : ui_kit_blend(UI_COLOR_SURFACE_CONTROL, lit, a);
        border = ui_kit_blend(UI_COLOR_BORDER_STRONG, UI_COLOR_SCROLL_THUMB, a);
        text_color = UI_COLOR_TEXT_PRIMARY;
    }
    ui_kit_round_box(x, y, w, h, 6, UI_RGB(fill), UI_RGB(border));
    int tw = ui_kit_text_width(text, 14), th = ui_kit_text_height(text, 14);
    ui_kit_text(text, 14, x + (w - tw) / 2, y + (h - th) / 2 + (pressed ? 1 : 0), UI_RGB(text_color));
}

void ui_kit_button(const char *text, int x, int y, int w, int h, int enabled, int primary) {
    ui_kit_button_styled(text, x, y, w, h, enabled, primary ? UI_BUTTON_PRIMARY : UI_BUTTON_NORMAL);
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
    if (n > (int)sizeof(probe) - 4) n = ui_utf8_prev_boundary(text, (int)sizeof(probe) - 4);
    while (n > 0) {
        memcpy(probe, text, (size_t)n);
        memcpy(probe + n, "...", 4);
        if (font_measure_text(probe, (font_weight_t)weight, size) <= max_w) break;
        n = ui_utf8_prev_boundary(text, n);
    }
    if (n > out_size - 4) n = ui_utf8_prev_boundary(text, out_size - 4);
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

void ui_kit_chip(const char *text, int size, int x, int y, int w, int h, int chosen) {
    char fitted[120];
    ui_kit_round_box(x, y, w, h, 8, UI_RGB(UI_COLOR_SURFACE_RAISED), UI_RGB(UI_COLOR_SURFACE_BORDER));
    if (chosen) ui_kit_outline(x, y, w, h, 9, UI_RGB(UI_COLOR_INFO));
    ui_kit_fit_text(text, size, w - 10, fitted, sizeof(fitted));
    ui_kit_text(fitted, size, x + (w - ui_kit_text_width(fitted, size)) / 2, y + (h - ui_kit_text_height("A", size)) / 2, UI_RGB(UI_COLOR_TEXT_BRIGHT));
}

void ui_kit_shutdown(void) {
    for (int i = 0; i < TEXT_CACHE; i++) { if (g_text[i].tex) window_destroy_texture(g_text[i].tex); memset(&g_text[i], 0, sizeof(g_text[i])); }
    for (int i = 0; i < CORNER_SETS; i++) {
        for (int k = 0; k < 3; k++)
            for (int c = 0; c < 4; c++)
                if (g_corners[i].tex[k][c]) window_destroy_texture(g_corners[i].tex[k][c]);
        memset(&g_corners[i], 0, sizeof(g_corners[i]));
    }
}

void ui_kit_spinner(int center_x, int center_y, int radius) {
    static const int dx[8] = { 0, 707, 1000, 707, 0, -707, -1000, -707 };
    static const int dy[8] = { -1000, -707, 0, 707, 1000, 707, 0, -707 };
    int lead = (int)((SDL_GetTicks() / 90u) % 8u);
    int size = radius / 3 + 2;
    for (int i = 0; i < 8; i++) {
        int age = (lead - i + 8) % 8;
        ui_color_t shade = ui_theme_grey(215 - age * 22);
        int x = center_x + dx[i] * radius / 1000 - size / 2;
        int y = center_y + dy[i] * radius / 1000 - size / 2;
        ui_kit_rect(x, y, size, size, size / 2, shade.r, shade.g, shade.b);
    }
}
