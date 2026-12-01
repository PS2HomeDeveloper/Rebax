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

#include "core/i18n.h"
#include "editor/ui/theme.h"
#include <stdio.h>
#include <string.h>

#include "editor/dialogs/packages.h"
#include "packages/package_manager.h"
#include "editor/ui/icon_atlas.h"
#include "editor/ui/base.h"
#include "editor/ui/draw_kit.h"
#include "editor/ui/dialog.h"
#include "editor/ui/windows.h"
#include "editor/ui/scrollbar.h"
#include "platform/common/window.h"

#define DIALOG_MAX_W 720
#define DIALOG_MAX_H 580
#define TITLEBAR_H 40
#define PAD 20
#define ROW_H 42
#define CLOSE_SIZE 22
#define ARROW_SIZE 16
#define INDENT 34
#define HEADER_H 118
#define TEMPLATES_H 66
#define PROGRESS_H 30
#define FOOTER_H 46
#define BTN_H 30

typedef struct {
    int platform;
    int arch;
    int y;
} row_t;

typedef struct {
    int x, y, w, h;
    int list_x, list_y, list_w, list_h;
    int templates_y, progress_y;
} layout_t;

typedef struct {
    window_texture_t *tex;
    int w, h;
    char text[420];
} cached_text_t;

static int g_open;
static int g_ready;
static int g_expanded[PKG_PLATFORM_COUNT];
static int g_scroll;
static int g_press_active, g_press_in_list, g_dragged, g_press_x, g_press_y;
static int g_dragging;
static int g_content_h;

static window_texture_t *g_title_tex;
static int g_title_w, g_title_h;
static window_texture_t *g_section_tex, *g_templates_tex, *g_templates_empty_tex, *g_compiler_tex;
static int g_section_w, g_section_h, g_templates_w, g_templates_h, g_templates_empty_w, g_templates_empty_h;
static int g_compiler_w, g_compiler_h;
static window_texture_t *g_platform_tex[PKG_PLATFORM_COUNT];
static int g_platform_w[PKG_PLATFORM_COUNT], g_platform_h[PKG_PLATFORM_COUNT];
static window_texture_t *g_arch_tex[PKG_PLATFORM_COUNT][4];
static int g_arch_w[PKG_PLATFORM_COUNT][4], g_arch_h[PKG_PLATFORM_COUNT][4];
static window_texture_t *g_state_tex[4];
static int g_state_w[4], g_state_h[4];
static labeled_button_t g_install_btn, g_remove_btn;
static window_texture_t *g_install_shape, *g_install_text, *g_remove_shape, *g_remove_text;
static cached_text_t g_title_line, g_message_line, g_percent_line, g_host_cache;

static const char *STATE_TEXT[4] = { "Not installed", "Partially installed", "Installed", "Not available on iOS" };

static void ensure_ready(void) {
    if (g_ready) return;
    g_ready = 1;
    font_init();
    g_title_tex = ui_make_text_texture("Export Packages", FONT_WEIGHT_BOLD, 18, &g_title_w, &g_title_h);
    g_section_tex = ui_make_text_texture("Compilers and SDKs", FONT_WEIGHT_BOLD, 15, &g_section_w, &g_section_h);
    g_templates_tex = ui_make_text_texture("Export Templates", FONT_WEIGHT_BOLD, 15, &g_templates_w, &g_templates_h);
    g_templates_empty_tex = ui_make_text_texture("No export templates are available yet.", FONT_WEIGHT_REGULAR, 12,
                                                 &g_templates_empty_w, &g_templates_empty_h);
    g_compiler_tex = ui_make_text_texture("Compiler (clang) for this device", FONT_WEIGHT_REGULAR, 14,
                                          &g_compiler_w, &g_compiler_h);
    for (int p = 0; p < PKG_PLATFORM_COUNT; p++) {
        g_platform_tex[p] = ui_make_text_texture(package_platform_name(p), FONT_WEIGHT_BOLD, 14,
                                                 &g_platform_w[p], &g_platform_h[p]);
        for (int a = 0; a < package_platform_arch_count(p); a++)
            g_arch_tex[p][a] = ui_make_text_texture(package_arch_name(p, a), FONT_WEIGHT_REGULAR, 14,
                                                    &g_arch_w[p][a], &g_arch_h[p][a]);
    }
    for (int s = 0; s < 4; s++)
        g_state_tex[s] = ui_make_text_texture(STATE_TEXT[s], FONT_WEIGHT_REGULAR, 12, &g_state_w[s], &g_state_h[s]);

    g_install_btn = labeled_button_create("Install", FONT_WEIGHT_REGULAR, 13, 14, 6, 4,
                                          UI_COLOR_BUTTON_BLUE.r, UI_COLOR_BUTTON_BLUE.g, UI_COLOR_BUTTON_BLUE.b);
    g_remove_btn = labeled_button_create("Uninstall", FONT_WEIGHT_REGULAR, 13, 14, 6, 4, UI_RGB(UI_COLOR_DANGER_BG));
    if (g_install_btn.width > 0) {
        g_install_shape = window_create_texture(g_install_btn.shape_img.pixels, g_install_btn.shape_img.px_w, g_install_btn.shape_img.px_h);
        g_install_text = window_create_texture(g_install_btn.text_img.pixels, g_install_btn.text_img.px_w, g_install_btn.text_img.px_h);
    }
    if (g_remove_btn.width > 0) {
        g_remove_shape = window_create_texture(g_remove_btn.shape_img.pixels, g_remove_btn.shape_img.px_w, g_remove_btn.shape_img.px_h);
        g_remove_text = window_create_texture(g_remove_btn.text_img.pixels, g_remove_btn.text_img.px_w, g_remove_btn.text_img.px_h);
    }
}

static void cache_set(cached_text_t *c, const char *text, int size) {
    if (strcmp(c->text, text) == 0 && (c->tex || text[0] == '\0')) return;
    if (c->tex) window_destroy_texture(c->tex);
    c->tex = NULL;
    snprintf(c->text, sizeof(c->text), "%s", text);
    if (text[0]) c->tex = ui_make_text_texture(text, FONT_WEIGHT_REGULAR, size, &c->w, &c->h);
}

static void cache_free(cached_text_t *c) {
    if (c->tex) window_destroy_texture(c->tex);
    memset(c, 0, sizeof(*c));
}

static ui_dialog_drag_t g_drag;
static ui_window_t g_win = UI_WINDOW_INIT(packages_dialog_is_open, packages_dialog_update, packages_dialog_draw);

static void compute_layout(int window_w, int window_h, layout_t *l, int interactive) {
    l->w = window_w - 40 < DIALOG_MAX_W ? window_w - 40 : DIALOG_MAX_W;
    l->h = window_h - 40 < DIALOG_MAX_H ? window_h - 40 : DIALOG_MAX_H;
    if (l->w < 320) l->w = 320;
    if (l->h < 360) l->h = 360;
    ui_dialog_place(&g_drag, interactive, window_w, window_h, l->w, l->h, 320, 360, TITLEBAR_H, 1, &l->x, &l->y, &l->w, &l->h);
    l->list_x = l->x + PAD;
    l->list_w = l->w - PAD * 2;
    l->list_y = l->y + TITLEBAR_H + HEADER_H;
    l->progress_y = l->y + l->h - PAD - FOOTER_H - PROGRESS_H;
    l->templates_y = l->progress_y - TEMPLATES_H - 8;
    l->list_h = l->templates_y - 8 - l->list_y;
    if (l->list_h < ROW_H) l->list_h = ROW_H;
}

static int build_rows(row_t *rows, int cap) {
    int n = 0, y = 0;
    for (int p = 0; p < PKG_PLATFORM_COUNT && n < cap; p++) {
        rows[n].platform = p; rows[n].arch = -1; rows[n].y = y; n++; y += ROW_H;
        if (g_expanded[p] && package_platform_has_archs(p)) {
            for (int a = 0; a < package_platform_arch_count(p) && n < cap; a++) {
                rows[n].platform = p; rows[n].arch = a; rows[n].y = y; n++; y += ROW_H;
            }
        }
    }
    g_content_h = y;
    return n;
}

static int button_x(const layout_t *l, const labeled_button_t *b, int scrollbar) {
    return l->list_x + l->list_w - (scrollbar ? UI_SCROLLBAR_WIDTH + 6 : 0) - b->width - 10;
}

static int is_installed_row(const row_t *r) {
    if (r->arch < 0) {
        if (package_platform_has_archs(r->platform) && g_expanded[r->platform]) return -1;
        return package_platform_state(r->platform) == PKG_STATE_INSTALLED;
    }
    return package_arch_state(r->platform, r->arch) == PKG_STATE_INSTALLED;
}

static pkg_state_t row_state(const row_t *r) {
    if (r->arch < 0) return package_platform_state(r->platform);
    return package_arch_state(r->platform, r->arch);
}

#define CANCEL_W 70
#define PAUSE_W 78
#define BAR_W 64
#define CTRL_H 28

typedef struct { int cancel_x, pause_x, bar_x, text_right; } ctrl_layout_t;

static void ctrl_layout(const pkg_row_t *rs, int right_edge, ctrl_layout_t *c) {
    int x = right_edge;
    c->cancel_x = c->pause_x = c->bar_x = -1;
    if (rs->owned && !rs->remove) {
        c->cancel_x = x - CANCEL_W;
        c->pause_x = c->cancel_x - 8 - PAUSE_W;
        x = c->pause_x - 12;
    }
    if (!rs->remove) {
        c->bar_x = x - BAR_W;
        x = c->bar_x - 10;
    }
    c->text_right = x;
}

static void request_text(const pkg_row_t *rs, char *out, size_t cap) {
    if (rs->remove) snprintf(out, cap, "Removing");
    else if (rs->kind == PKG_ROW_PAUSED) snprintf(out, cap, "Paused %d%%", rs->percent);
    else if (rs->kind == PKG_ROW_QUEUED) snprintf(out, cap, "Waiting");
    else snprintf(out, cap, "%s %d%%", rs->extracting ? "Extracting" : "Downloading", rs->percent);
}

static void draw_request(const pkg_row_t *rs, int right_edge, int cy) {
    ctrl_layout_t c;
    ctrl_layout(rs, right_edge, &c);
    if (c.cancel_x >= 0) {
        ui_kit_button("Cancel", c.cancel_x, cy - CTRL_H / 2, CANCEL_W, CTRL_H, 1, 0);
        int paused = rs->kind == PKG_ROW_PAUSED;
        ui_kit_button(paused ? "Resume" : "Pause", c.pause_x, cy - CTRL_H / 2, PAUSE_W, CTRL_H, paused || !rs->extracting, paused);
    }
    if (c.bar_x >= 0) {
        window_fill_rect(c.bar_x, cy - 3, BAR_W, 6, UI_RGB(UI_COLOR_SURFACE_RAISED));
        int w = BAR_W * rs->percent / 100;
        if (w > 0) window_fill_rect(c.bar_x, cy - 3, w, 6, rs->kind == PKG_ROW_PAUSED ? UI_RGB(UI_COLOR_WARNING) : UI_RGB(UI_COLOR_BUTTON_BLUE));
    }
    char text[48];
    request_text(rs, text, sizeof(text));
    int th = ui_kit_text_height(text, 12);
    ui_kit_text(text, 12, c.text_right - ui_kit_text_width(text, 12), cy - th / 2, 170, 175, 182);
}

static int request_click(const pkg_row_t *rs, int platform, int arch, int right_edge, int cy, int mx, int my) {
    ctrl_layout_t c;
    ctrl_layout(rs, right_edge, &c);
    if (c.cancel_x < 0) return 0;
    if (ui_point_in_rect(mx, my, c.cancel_x, cy - CTRL_H / 2, CANCEL_W, CTRL_H)) {
        package_row_cancel(platform, arch);
        return 1;
    }
    if (ui_point_in_rect(mx, my, c.pause_x, cy - CTRL_H / 2, PAUSE_W, CTRL_H)) {
        if (rs->kind == PKG_ROW_PAUSED) package_row_resume(platform, arch);
        else package_row_pause(platform, arch);
        return 1;
    }
    return 0;
}

void packages_dialog_open(void) {
    ui_dialog_drag_reset(&g_drag);
    ensure_ready();
    icon_atlas_init();
    g_press_active = 0;
    package_manager_init();
    package_refresh_states();
    g_scroll = 0;
    g_open = 1;
    ui_windows_show(&g_win);
}

int packages_dialog_is_open(void) { return g_open; }

void packages_dialog_update(int window_w, int window_h) {
    if (!g_open) return;
    layout_t l;
    compute_layout(window_w, window_h, &l, 1);
    int mx = window_mouse_x(), my = window_mouse_y();

    row_t rows[64];
    int count = build_rows(rows, 64);
    ui_scrollbar_update(&g_scroll, &g_dragging, l.list_x, l.list_w, l.list_y, l.list_h, g_content_h, ROW_H);
    int pressed = window_mouse_left_just_pressed();
    int down = window_mouse_left_down();
    int list_click = 0;
    if (pressed) {
        g_press_active = 1;
        g_dragged = 0;
        g_press_x = mx;
        g_press_y = my;
        g_press_in_list = !g_dragging && ui_point_in_rect(mx, my, l.list_x, l.list_y, l.list_w, l.list_h);
    }
    if (g_press_active && g_press_in_list && down) {
        int moved = my - g_press_y;
        if (!g_dragged && (moved > 14 || moved < -14)) g_dragged = 1;
        if (g_dragged) g_scroll -= window_mouse_delta_y();
    }
    if (g_press_active && !down) {
        g_press_active = 0;
        if (g_press_in_list && !g_dragged) list_click = 1;
    }
    int max_scroll = g_content_h - l.list_h;
    if (max_scroll < 0) max_scroll = 0;
    if (g_scroll > max_scroll) g_scroll = max_scroll;
    if (g_scroll < 0) g_scroll = 0;

    if (pressed && ui_dialog_close_button_hit(mx, my, l.x + l.w - PAD - CLOSE_SIZE, l.y + (TITLEBAR_H - CLOSE_SIZE) / 2, CLOSE_SIZE)) {
        g_open = 0;
        return;
    }
    {
        int close_w = 96;
        if (pressed && ui_kit_clicked(l.x + l.w - PAD - close_w, l.y + l.h - PAD - BTN_H, close_w, BTN_H)) {
            g_open = 0;
            return;
        }
    }
    if (!package_host_supported()) return;

    {
        pkg_row_t cr;
        package_row_status(-1, -1, &cr);
        int comp_cy = l.y + TITLEBAR_H + 70 + (ROW_H - 4) / 2;
        if (pressed && cr.kind != PKG_ROW_IDLE) {
            if (request_click(&cr, -1, -1, l.list_x + l.list_w - 12, comp_cy, mx, my)) return;
        } else if (pressed && package_host_compiler_state() == PKG_STATE_NOT_INSTALLED) {
            int bx = l.x + l.w - PAD - g_install_btn.width;
            int by = l.y + TITLEBAR_H + 70 + (ROW_H - g_install_btn.height) / 2;
            if (ui_point_in_rect(mx, my, bx, by, g_install_btn.width, g_install_btn.height)) {
                package_install_host_compiler();
                return;
            }
        }
    }

    if (!list_click) return;
    mx = g_press_x;
    my = g_press_y;
    int scrollbar = g_content_h > l.list_h;
    for (int i = 0; i < count; i++) {
        row_t *r = &rows[i];
        int ry = l.list_y + r->y - g_scroll;
        if (my < ry || my >= ry + ROW_H) continue;
        int installed = is_installed_row(r);
        pkg_state_t st = row_state(r);
        pkg_row_t rs;
        package_row_status(r->platform, r->arch, &rs);
        int right = l.list_x + l.list_w - (scrollbar ? UI_SCROLLBAR_WIDTH + 6 : 0) - 10;
        if (rs.kind != PKG_ROW_IDLE) {
            if (request_click(&rs, r->platform, r->arch, right, ry + (ROW_H - 2) / 2, mx, my)) return;
        } else if (installed != -1 && st != PKG_STATE_UNAVAILABLE) {
            const labeled_button_t *b = installed ? &g_remove_btn : &g_install_btn;
            int bx = button_x(&l, b, scrollbar);
            int by = ry + (ROW_H - b->height) / 2;
            if (ui_point_in_rect(mx, my, bx, by, b->width, b->height)) {
                if (r->arch < 0) {
                    if (installed) package_uninstall_platform(r->platform);
                    else package_install_platform(r->platform);
                } else {
                    if (installed) package_uninstall_arch(r->platform, r->arch);
                    else package_install_arch(r->platform, r->arch);
                }
                return;
            }
        }
        if (r->arch < 0 && package_platform_has_archs(r->platform)) {
            g_expanded[r->platform] = !g_expanded[r->platform];
        }
        return;
    }
}

static void draw_button(const labeled_button_t *b, window_texture_t *shape, window_texture_t *text, int x, int y) {
    if (shape) window_draw_texture(shape, x, y, b->width, b->height);
    if (text) window_draw_texture(text, x + b->text_offset_x, y + b->text_offset_y, b->text_img.width, b->text_img.height);
}

static void state_color(pkg_state_t s, unsigned char *r, unsigned char *g, unsigned char *b) {
    if (s == PKG_STATE_INSTALLED) { *r = 92; *g = 184; *b = 92; }
    else if (s == PKG_STATE_PARTIAL) { *r = 220; *g = 195; *b = 125; }
    else if (s == PKG_STATE_UNAVAILABLE) { *r = 217; *g = 92; *b = 92; }
    else { *r = 170; *g = 175; *b = 182; }
}

static void draw_state(pkg_state_t s, int right_x, int cy) {
    unsigned char r, g, b;
    state_color(s, &r, &g, &b);
    if (g_state_tex[s]) window_draw_texture_tinted(g_state_tex[s], right_x - g_state_w[s], cy - g_state_h[s] / 2,
                                                   g_state_w[s], g_state_h[s], r, g, b);
}

void packages_dialog_draw(int window_w, int window_h) {
    if (!g_open) return;
    layout_t l;
    compute_layout(window_w, window_h, &l, 0);
    ui_dialog_draw_backdrop(window_w, window_h);
    ui_dialog_draw_frame(l.x, l.y, l.w, l.h);
    window_fill_rect(l.x, l.y, l.w, TITLEBAR_H, UI_RGB(UI_COLOR_SURFACE_PANEL));
    ui_dialog_draw_title_left(g_title_tex, g_title_w, g_title_h, l.x, l.y, TITLEBAR_H, PAD);
    ui_dialog_draw_close_button(l.x + l.w - PAD - CLOSE_SIZE, l.y + (TITLEBAR_H - CLOSE_SIZE) / 2, CLOSE_SIZE);

    int hx = l.x + PAD;
    int hy = l.y + TITLEBAR_H + 14;
    if (g_section_tex) window_draw_texture(g_section_tex, hx, hy, g_section_w, g_section_h);
    static char host_line[96];
    snprintf(host_line, sizeof(host_line), tr("This device: %s"), package_host_text());
    cache_set(&g_host_cache, host_line, 12);
    if (g_host_cache.tex) window_draw_texture_tinted(g_host_cache.tex, hx, hy + g_section_h + 6, g_host_cache.w, g_host_cache.h, UI_RGB(UI_COLOR_TEXT_MUTED));

    int comp_y = l.y + TITLEBAR_H + 70;
    window_fill_rect(l.list_x, comp_y, l.list_w, ROW_H - 4, UI_RGB(UI_COLOR_SURFACE_CONTROL));
    if (g_compiler_tex) window_draw_texture(g_compiler_tex, l.list_x + 12, comp_y + (ROW_H - 4 - g_compiler_h) / 2, g_compiler_w, g_compiler_h);
    pkg_state_t cs = package_host_compiler_state();
    int right = l.list_x + l.list_w - 12;
    pkg_row_t crs;
    package_row_status(-1, -1, &crs);
    if (crs.kind != PKG_ROW_IDLE) {
        draw_request(&crs, l.list_x + l.list_w - 12, comp_y + (ROW_H - 4) / 2);
    } else {
        if (cs == PKG_STATE_NOT_INSTALLED) {
            draw_button(&g_install_btn, g_install_shape, g_install_text, l.list_x + l.list_w - g_install_btn.width, comp_y + (ROW_H - g_install_btn.height) / 2);
            right = l.list_x + l.list_w - g_install_btn.width - 12;
        }
        draw_state(cs, right, comp_y + (ROW_H - 4) / 2);
    }

    window_fill_rect(l.list_x, l.list_y - 4, l.list_w, l.list_h + 8, UI_RGB(UI_COLOR_SURFACE_PANEL));
    window_set_clip_rect(l.list_x, l.list_y, l.list_w, l.list_h);
    row_t rows[64];
    int count = build_rows(rows, 64);
    int scrollbar = g_content_h > l.list_h;
    int mx = window_mouse_x(), my = window_mouse_y();
    for (int i = 0; i < count; i++) {
        row_t *r = &rows[i];
        int ry = l.list_y + r->y - g_scroll;
        if (ry + ROW_H < l.list_y || ry > l.list_y + l.list_h) continue;
        int is_arch = r->arch >= 0;
        int hover = ui_point_in_rect(mx, my, l.list_x, ry, l.list_w, ROW_H) && ui_point_in_rect(mx, my, l.list_x, l.list_y, l.list_w, l.list_h);
        if (hover) window_fill_rect(l.list_x, ry, l.list_w, ROW_H - 2, UI_COLOR_HOVER_BLUE.r, UI_COLOR_HOVER_BLUE.g, UI_COLOR_HOVER_BLUE.b);
        else window_fill_rect(l.list_x, ry, l.list_w, ROW_H - 2, UI_RGB(UI_COLOR_SURFACE_BORDER));
        int cy = ry + (ROW_H - 2) / 2;
        int tx = l.list_x + 12 + (is_arch ? INDENT : 0);
        if (!is_arch && package_platform_has_archs(r->platform)) {
            icon_atlas_draw_rotated(ICON_arrow_right, tx, cy - ARROW_SIZE / 2, ARROW_SIZE, g_expanded[r->platform] ? 90.0 : 0.0);
            tx += ARROW_SIZE + 8;
        } else if (!is_arch) {
            tx += ARROW_SIZE + 8;
        }
        if (is_arch) {
            if (g_arch_tex[r->platform][r->arch]) window_draw_texture(g_arch_tex[r->platform][r->arch], tx, cy - g_arch_h[r->platform][r->arch] / 2, g_arch_w[r->platform][r->arch], g_arch_h[r->platform][r->arch]);
        } else if (g_platform_tex[r->platform]) {
            window_draw_texture(g_platform_tex[r->platform], tx, cy - g_platform_h[r->platform] / 2, g_platform_w[r->platform], g_platform_h[r->platform]);
        }
        int installed = is_installed_row(r);
        pkg_state_t st = row_state(r);
        int right_edge = l.list_x + l.list_w - (scrollbar ? UI_SCROLLBAR_WIDTH + 6 : 0) - 10;
        pkg_row_t rs;
        package_row_status(r->platform, r->arch, &rs);
        if (rs.kind != PKG_ROW_IDLE) {
            draw_request(&rs, right_edge, cy);
            continue;
        }
        if (installed != -1 && st != PKG_STATE_UNAVAILABLE) {
            const labeled_button_t *b = installed ? &g_remove_btn : &g_install_btn;
            draw_button(b, installed ? g_remove_shape : g_install_shape, installed ? g_remove_text : g_install_text,
                        right_edge - b->width, ry + (ROW_H - 2 - b->height) / 2);
            right_edge -= b->width + 14;
        } else {
            right_edge -= 4;
        }
        if (!(r->arch < 0 && g_expanded[r->platform] && package_platform_has_archs(r->platform))) draw_state(st, right_edge, cy);
    }
    window_clear_clip_rect();
    ui_scrollbar_draw(g_scroll, l.list_x, l.list_w, l.list_y, l.list_h, g_content_h);

    if (g_templates_tex) window_draw_texture(g_templates_tex, l.list_x, l.templates_y, g_templates_w, g_templates_h);
    if (g_templates_empty_tex) window_draw_texture_tinted(g_templates_empty_tex, l.list_x, l.templates_y + g_templates_h + 8,
                                                          g_templates_empty_w, g_templates_empty_h, UI_RGB(UI_COLOR_TEXT_MUTED));

    pkg_status_t st;
    package_get_status(&st);
    cache_set(&g_message_line, st.message, 12);
    if (g_message_line.tex) {
        unsigned char r = 170, g = 175, b = 182;
        if (st.message_kind == PKG_MSG_ERROR) { r = 217; g = 92; b = 92; }
        else if (st.message_kind == PKG_MSG_WARNING) { r = 220; g = 195; b = 125; }
        else if (st.message_kind == PKG_MSG_INFO) { r = 92; g = 184; b = 92; }
        window_draw_texture_tinted(g_message_line.tex, l.list_x, l.progress_y + 6, g_message_line.w, g_message_line.h, r, g, b);
    }

    ui_kit_button("Close", l.x + l.w - PAD - 96, l.y + l.h - PAD - BTN_H, 96, BTN_H, 1, 0);
}

void packages_dialog_shutdown(void) {
    window_texture_t **singles[] = { &g_title_tex, &g_section_tex, &g_templates_tex, &g_templates_empty_tex, &g_compiler_tex,
                                     &g_install_shape, &g_install_text, &g_remove_shape, &g_remove_text };
    for (size_t i = 0; i < sizeof(singles) / sizeof(singles[0]); i++) {
        if (*singles[i]) window_destroy_texture(*singles[i]);
        *singles[i] = NULL;
    }
    for (int p = 0; p < PKG_PLATFORM_COUNT; p++) {
        if (g_platform_tex[p]) window_destroy_texture(g_platform_tex[p]);
        g_platform_tex[p] = NULL;
        for (int a = 0; a < 4; a++) {
            if (g_arch_tex[p][a]) window_destroy_texture(g_arch_tex[p][a]);
            g_arch_tex[p][a] = NULL;
        }
    }
    for (int s = 0; s < 4; s++) {
        if (g_state_tex[s]) window_destroy_texture(g_state_tex[s]);
        g_state_tex[s] = NULL;
    }
    labeled_button_free(&g_install_btn);
    labeled_button_free(&g_remove_btn);
    cache_free(&g_title_line);
    cache_free(&g_message_line);
    cache_free(&g_percent_line);
    cache_free(&g_host_cache);
    package_manager_shutdown();
    g_open = 0;
    g_ready = 0;
}
