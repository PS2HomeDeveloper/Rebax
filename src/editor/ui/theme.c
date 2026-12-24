/*
 * Copyright (c) 2026 PS2HomeDeveloper
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "editor/ui/theme.h"
#include "app/i18n.h"

#include <string.h>

#include "editor/development/script/code_syntax.h"
#include "platform/common/system_theme.h"
#include "platform/common/window.h"

ui_palette_t g_ui_palette = {
    .black_muted = {0x10, 0x11, 0x14, 0xFF},
    .gray_muted = {0x2C, 0x2E, 0x34, 0xFF},
    .button_blue = {0x22, 0x8F, 0x88, 0xFF},
    .viewport_black = {0x00, 0x00, 0x00, 0xFF},
    .panel_bg = {0x1E, 0x1F, 0x24, 0xFF},
    .hover_blue = {0x1B, 0x75, 0x6F, 0xFF},
    .header = {0x17, 0x18, 0x1C, 0xFF},
    .accent_bright = {0x3D, 0xD6, 0xC6, 0xFF},
    .backdrop = {0x00, 0x00, 0x00, 0xFF},
    .surface_base = {0x16, 0x17, 0x1B, 0xFF},
    .surface_raised = {0x25, 0x26, 0x2C, 0xFF},
    .surface_panel = {0x1E, 0x1F, 0x24, 0xFF},
    .surface_control = {0x2C, 0x2E, 0x34, 0xFF},
    .surface_border = {0x34, 0x36, 0x3D, 0xFF},
    .border_strong = {0x40, 0x43, 0x4B, 0xFF},
    .scroll_track = {0x2C, 0x2E, 0x34, 0xFF},
    .scroll_thumb = {0x5C, 0x60, 0x6B, 0xFF},
    .text_bright = {0xF4, 0xF6, 0xFA, 0xFF},
    .text_primary = {0xDF, 0xE2, 0xE8, 0xFF},
    .text_muted = {0x9C, 0xA3, 0xAF, 0xFF},
    .text_faint = {0x7C, 0x83, 0x8F, 0xFF},
    .text_disabled = {0x56, 0x5C, 0x68, 0xFF},
    .selection = {0x4B, 0x9B, 0xFF, 0xFF},
    .info = {0x50, 0x9B, 0xD2, 0xFF},
    .code_cyan = {0x5A, 0xD2, 0xF0, 0xFF},
    .success = {0x46, 0xDC, 0x78, 0xFF},
    .warning = {0xF5, 0xBE, 0x37, 0xFF},
    .warning_soft = {0xDC, 0xC3, 0x7D, 0xFF},
    .danger = {0xEB, 0x69, 0x5F, 0xFF},
    .danger_soft = {0xF0, 0x96, 0x8C, 0xFF},
    .danger_bg = {0x5A, 0x28, 0x28, 0xFF},
    .icon = {0xFF, 0xFF, 0xFF, 0xFF},
    .on_accent = {0xFF, 0xFF, 0xFF, 0xFF},
};

typedef struct {
    const char *id;
    const char *name;
    unsigned char base[3];
    unsigned char accent[3];
    int neutral;
} theme_def_t;

static const theme_def_t g_themes[] = {
    {"rebax", "Rebax", {0x16, 0x17, 0x1B}, {0x3D, 0xD6, 0xC6}, 0},
    {"midnight", "Midnight", {0x13, 0x17, 0x22}, {0x5B, 0x9D, 0xFF}, 0},
    {"ocean", "Ocean", {0x10, 0x1A, 0x1E}, {0x2F, 0xB8, 0xE6}, 0},
    {"forest", "Forest", {0x14, 0x1A, 0x16}, {0x4A, 0xDE, 0x80}, 0},
    {"violet", "Violet", {0x1A, 0x17, 0x22}, {0xA7, 0x8B, 0xFA}, 0},
    {"rose", "Rose", {0x1E, 0x16, 0x19}, {0xF4, 0x72, 0xB6}, 0},
    {"crimson", "Crimson", {0x1C, 0x14, 0x15}, {0xF0, 0x5A, 0x5A}, 0},
    {"amber", "Amber", {0x1B, 0x18, 0x12}, {0xF5, 0xA6, 0x23}, 0},
    {"sunset", "Sunset", {0x1E, 0x16, 0x13}, {0xFF, 0x7A, 0x45}, 0},
    {"mint", "Mint", {0x12, 0x1A, 0x18}, {0x6E, 0xE7, 0xB7}, 0},
    {"slate", "Slate", {0x17, 0x1A, 0x1F}, {0x94, 0xA3, 0xB8}, 0},
    {"graphite", "Graphite", {0x1A, 0x1A, 0x1A}, {0xB8, 0xBE, 0xC9}, 0},
    {"black", "Pure Black", {0x00, 0x00, 0x00}, {0x00, 0xE5, 0xA0}, 0},
    {"nord", "Nord", {0x24, 0x29, 0x33}, {0x88, 0xC0, 0xD0}, 0},
    {"dracula", "Dracula", {0x21, 0x22, 0x2C}, {0xBD, 0x93, 0xF9}, 0},
    {"monokai", "Monokai", {0x23, 0x24, 0x1F}, {0xA6, 0xE2, 0x2E}, 0},
    {"solar", "Solar", {0x0A, 0x26, 0x30}, {0x2A, 0xA1, 0x98}, 0},
    {"coffee", "Coffee", {0x1C, 0x17, 0x14}, {0xD2, 0xA6, 0x79}, 0},
    {"neon", "Neon", {0x15, 0x0F, 0x1E}, {0xFF, 0x4D, 0xDB}, 0},
    {"ice", "Ice", {0x16, 0x1B, 0x22}, {0xA5, 0xD8, 0xFF}, 0},
    {"white", "White", {0x1E, 0x1E, 0x1F}, {0x9A, 0xA0, 0xAD}, 1}
};

#define THEME_COUNT ((int)(sizeof(g_themes) / sizeof(g_themes[0])))

static int g_current = 0;
static int g_mode = 0;
static int g_light = 0;
static unsigned g_revision = 1;

static unsigned char clamp(int v) { return (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v)); }

static ui_color_t shade(const unsigned char *base, int delta, int tint) {
    ui_color_t c;
    c.r = clamp(base[0] + delta);
    c.g = clamp(base[1] + delta + (tint ? 1 : 0));
    c.b = clamp(base[2] + delta + (tint ? 2 : 0));
    c.a = 0xFF;
    return c;
}

static ui_color_t mix(const unsigned char *a, const unsigned char *b, int percent) {
    ui_color_t c;
    c.r = clamp((a[0] * (100 - percent) + b[0] * percent) / 100);
    c.g = clamp((a[1] * (100 - percent) + b[1] * percent) / 100);
    c.b = clamp((a[2] * (100 - percent) + b[2] * percent) / 100);
    c.a = 0xFF;
    return c;
}

static ui_color_t scale(const unsigned char *a, int percent) {
    ui_color_t c;
    c.r = clamp(a[0] * percent / 100);
    c.g = clamp(a[1] * percent / 100);
    c.b = clamp(a[2] * percent / 100);
    c.a = 0xFF;
    return c;
}

static void fill_status(ui_palette_t *p, int light) {
    if (light) {
        p->info = (ui_color_t){0x1F, 0x6F, 0xB0, 0xFF};
        p->code_cyan = (ui_color_t){0x00, 0x7F, 0xA3, 0xFF};
        p->success = (ui_color_t){0x1A, 0x8A, 0x48, 0xFF};
        p->warning = (ui_color_t){0xB8, 0x74, 0x00, 0xFF};
        p->warning_soft = (ui_color_t){0x8F, 0x6A, 0x1E, 0xFF};
        p->danger = (ui_color_t){0xC4, 0x3A, 0x2F, 0xFF};
        p->danger_soft = (ui_color_t){0xB5, 0x4F, 0x45, 0xFF};
        p->danger_bg = (ui_color_t){0xFB, 0xE1, 0xDE, 0xFF};
    } else {
        p->info = (ui_color_t){0x50, 0x9B, 0xD2, 0xFF};
        p->code_cyan = (ui_color_t){0x5A, 0xD2, 0xF0, 0xFF};
        p->success = (ui_color_t){0x46, 0xDC, 0x78, 0xFF};
        p->warning = (ui_color_t){0xF5, 0xBE, 0x37, 0xFF};
        p->warning_soft = (ui_color_t){0xDC, 0xC3, 0x7D, 0xFF};
        p->danger = (ui_color_t){0xEB, 0x69, 0x5F, 0xFF};
        p->danger_soft = (ui_color_t){0xF0, 0x96, 0x8C, 0xFF};
        p->danger_bg = (ui_color_t){0x5A, 0x28, 0x28, 0xFF};
    }
}

static void build_dark(const theme_def_t *t, ui_palette_t *p) {
    static const unsigned char white[3] = {0xF4, 0xF6, 0xFA};
    static const unsigned char grey[3] = {0x9C, 0xA3, 0xAF};
    p->surface_base = shade(t->base, 0, 0);
    p->surface_panel = shade(t->base, 8, 0);
    p->panel_bg = p->surface_panel;
    p->surface_raised = shade(t->base, 15, 1);
    p->surface_control = shade(t->base, 22, 1);
    p->gray_muted = p->surface_control;
    p->scroll_track = p->surface_control;
    p->surface_border = shade(t->base, 30, 1);
    p->border_strong = shade(t->base, 42, 1);
    p->header = shade(t->base, 1, 0);
    p->black_muted = shade(t->base, -6, 0);
    p->backdrop = (ui_color_t){0, 0, 0, 0xFF};
    p->viewport_black = p->backdrop;
    p->scroll_thumb = shade(t->base, 70, 1);
    p->accent_bright = (ui_color_t){t->accent[0], t->accent[1], t->accent[2], 0xFF};
    p->button_blue = scale(t->accent, 66);
    p->hover_blue = scale(t->accent, 52);
    p->text_bright = mix(white, t->accent, 4);
    p->text_primary = mix((const unsigned char[3]){0xDF, 0xE2, 0xE8}, t->accent, 3);
    p->text_muted = mix(grey, t->base, 6);
    p->text_faint = mix((const unsigned char[3]){0x7C, 0x83, 0x8F}, t->base, 6);
    p->text_disabled = mix((const unsigned char[3]){0x56, 0x5C, 0x68}, t->base, 10);
    p->selection = mix(t->accent, (const unsigned char[3]){0x4B, 0x9B, 0xFF}, strcmp(t->id, "rebax") == 0 ? 100 : 15);
    p->icon = (ui_color_t){0xFF, 0xFF, 0xFF, 0xFF};
    p->on_accent = (ui_color_t){0xFF, 0xFF, 0xFF, 0xFF};
    fill_status(p, 0);
}

static void build_light(const theme_def_t *t, ui_palette_t *p) {
    static const unsigned char white[3] = {0xFF, 0xFF, 0xFF};
    ui_color_t lb = mix(white, t->accent, t->neutral ? 0 : 7);
    unsigned char b[3] = {lb.r, lb.g, lb.b};
    unsigned char accent[3] = {t->accent[0], t->accent[1], t->accent[2]};
    p->surface_base = shade(b, 0, 0);
    p->surface_panel = shade(b, -6, 0);
    p->panel_bg = p->surface_panel;
    p->surface_raised = shade(b, -11, 0);
    p->surface_control = shade(b, -19, 0);
    p->gray_muted = p->surface_control;
    p->scroll_track = p->surface_control;
    p->surface_border = shade(b, -34, 0);
    p->border_strong = shade(b, -52, 0);
    p->header = shade(b, -3, 0);
    p->black_muted = shade(b, -10, 0);
    p->backdrop = (ui_color_t){0, 0, 0, 0xFF};
    p->viewport_black = p->backdrop;
    p->scroll_thumb = shade(b, -92, 0);
    p->accent_bright = scale(accent, 72);
    p->button_blue = scale(accent, 62);
    p->hover_blue = scale(accent, 50);
    p->text_bright = mix((const unsigned char[3]){0x12, 0x14, 0x1A}, accent, 4);
    p->text_primary = mix((const unsigned char[3]){0x26, 0x2A, 0x34}, accent, 3);
    p->text_muted = mix((const unsigned char[3]){0x58, 0x5F, 0x6C}, accent, 4);
    p->text_faint = mix((const unsigned char[3]){0x76, 0x7D, 0x8A}, accent, 4);
    p->text_disabled = mix((const unsigned char[3]){0xA8, 0xAE, 0xB8}, white, 10);
    p->selection = mix(accent, (const unsigned char[3]){0x4B, 0x9B, 0xFF}, 15);
    p->icon = (ui_color_t){0x30, 0x35, 0x40, 0xFF};
    p->on_accent = (ui_color_t){0xFF, 0xFF, 0xFF, 0xFF};
    fill_status(p, 1);
}

static void build_palette(const theme_def_t *t, int light, ui_palette_t *p) {
    if (light) build_light(t, p);
    else build_dark(t, p);
}

static void apply_palette(void) {
    build_palette(&g_themes[g_current], g_light, &g_ui_palette);
    code_syntax_set_light(g_light);
    if (g_light) window_set_text_color(g_ui_palette.text_bright.r, g_ui_palette.text_bright.g, g_ui_palette.text_bright.b);
    else window_set_text_color(255, 255, 255);
    g_revision++;
}

int ui_theme_count(void) { return THEME_COUNT; }
const char *ui_theme_id(int index) { return index >= 0 && index < THEME_COUNT ? g_themes[index].id : g_themes[0].id; }
const char *ui_theme_name(int index) { return index >= 0 && index < THEME_COUNT ? g_themes[index].name : g_themes[0].name; }
int ui_theme_current(void) { return g_current; }
unsigned ui_theme_revision(void) { return g_revision + i18n_revision(); }
int ui_theme_mode(void) { return g_mode; }
int ui_theme_is_light(void) { return g_light; }

static const char *g_mode_ids[3] = {"system", "light", "dark"};
const char *ui_theme_mode_id(int mode) { return mode >= 0 && mode < 3 ? g_mode_ids[mode] : g_mode_ids[0]; }

static int resolve_light(int mode) {
    if (mode == UI_MODE_LIGHT) return 1;
    if (mode == UI_MODE_DARK) return 0;
    return system_theme_prefers_dark() == 0;
}

void ui_theme_set_mode(int mode) {
    int light;
    if (mode < 0 || mode > 2) mode = UI_MODE_SYSTEM;
    light = resolve_light(mode);
    if (mode == g_mode && light == g_light && g_revision > 1) return;
    g_mode = mode;
    g_light = light;
    apply_palette();
}

void ui_theme_set_mode_by_id(const char *id) {
    int found = UI_MODE_SYSTEM;
    for (int i = 0; id != NULL && i < 3; i++) if (strcmp(g_mode_ids[i], id) == 0) found = i;
    ui_theme_set_mode(found);
}

void ui_theme_update_system(void) {
    static unsigned last = 0;
    unsigned now = window_ticks();
    int light;
    if (g_mode != UI_MODE_SYSTEM || now - last < 3000u) return;
    last = now;
    light = resolve_light(UI_MODE_SYSTEM);
    if (light != g_light) {
        g_light = light;
        apply_palette();
    }
}

void ui_theme_preview_mode(int index, int light, ui_color_t *base, ui_color_t *panel, ui_color_t *header, ui_color_t *accent) {
    ui_palette_t p;
    if (index < 0 || index >= THEME_COUNT) index = 0;
    build_palette(&g_themes[index], light, &p);
    if (base) *base = p.surface_base;
    if (panel) *panel = p.surface_raised;
    if (header) *header = p.surface_border;
    if (accent) *accent = light ? p.accent_bright : (ui_color_t){g_themes[index].accent[0], g_themes[index].accent[1], g_themes[index].accent[2], 0xFF};
}

void ui_theme_preview(int index, ui_color_t *base, ui_color_t *panel, ui_color_t *header, ui_color_t *accent) {
    ui_theme_preview_mode(index, g_light, base, panel, header, accent);
}

void ui_theme_set(int index) {
    if (index < 0 || index >= THEME_COUNT) index = 0;
    if (index == g_current && g_revision > 1) return;
    g_current = index;
    apply_palette();
}

void ui_theme_set_by_id(const char *id) {
    int found = 0;
    if (id != NULL) {
        for (int i = 0; i < THEME_COUNT; i++) {
            if (strcmp(g_themes[i].id, id) == 0) { found = i; break; }
        }
    }
    ui_theme_set(found);
}

ui_color_t ui_theme_grey(int v) {
    ui_color_t c;
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    if (!g_light) {
        c.r = c.g = c.b = (unsigned char)v;
        c.a = 0xFF;
        return c;
    }
    {
        int t = v <= 100 ? 0 : (v >= 235 ? 100 : (v - 100) * 100 / 135);
        ui_color_t lo = g_ui_palette.text_disabled, hi = g_ui_palette.text_bright;
        c.r = (unsigned char)(lo.r + (hi.r - lo.r) * t / 100);
        c.g = (unsigned char)(lo.g + (hi.g - lo.g) * t / 100);
        c.b = (unsigned char)(lo.b + (hi.b - lo.b) * t / 100);
        c.a = 0xFF;
    }
    return c;
}

ui_color_t ui_theme_text_on(ui_color_t fill) {
    int luma = (fill.r * 299 + fill.g * 587 + fill.b * 114) / 1000;
    return luma > 150 ? (ui_color_t){20, 22, 28, 0xFF} : (ui_color_t){0xFF, 0xFF, 0xFF, 0xFF};
}
