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
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "app/i18n.h"
#include "editor/core/output_log.h"
#include "editor/resource_editors/image_editor.h"
#include "editor/dialogs/prompt.h"
#include "editor/ui/common.h"
#include "editor/ui/dialog.h"
#include "editor/ui/kit.h"
#include "editor/ui/scrollbar.h"
#include "editor/ui/theme.h"
#include "editor/ui/windows.h"
#include "filesystem/rebax_fs.h"
#include "filesystem/rebax_paths.h"
#include "formats/image_loader.h"
#include "formats/image_ops.h"
#include "formats/image_writer.h"
#include "formats/tim/tim_codec.h"
#include "platform/common/window.h"
#include "filesystem/path_utils.h"

#define DEFAULT_W 920
#define DEFAULT_H 640
#define MIN_W 560
#define MIN_H 420
#define TITLEBAR_HEIGHT 40
#define CLOSE_BTN_SIZE 22
#define PANEL_W 156
#define TOP_H 34
#define BOTTOM_H 34
#define BTN_H 28
#define GAP 5
#define UNDO_MAX 24
#define UNDO_BYTES_MAX (256u * 1024u * 1024u)

enum { T_HAND = 100, T_PENCIL, T_ERASER, T_FILL, T_PICK, T_SELECT };
enum {
    A_UNDO = 1, A_REDO, A_ROT_L, A_ROT_R, A_FLIP_H, A_FLIP_V, A_CROP, A_RESIZE, A_SMOOTH,
    A_BRIGHT_DOWN, A_BRIGHT_UP, A_CONTRAST_DOWN, A_CONTRAST_UP, A_SAT_DOWN, A_SAT_UP,
    A_GRAY, A_INVERT, A_BLUR, A_SHARPEN, A_COLORS_16, A_COLORS_256, A_COLORS_32K,
    A_SAVE_BITS, A_SAVE, A_SAVE_COPY
};

typedef struct { unsigned char *px; int w, h; } snapshot_t;
typedef struct { int kind; int id; int id2; const char *label; const char *label2; } item_t;

static const item_t ITEMS[] = {
    {0, 0, 0, "Tools", NULL},
    {2, T_HAND, T_PENCIL, "Hand", "Pencil"},
    {2, T_ERASER, T_FILL, "Eraser", "Fill"},
    {2, T_PICK, T_SELECT, "Picker", "Select"},
    {0, 0, 0, "Edit", NULL},
    {2, A_UNDO, A_REDO, "Undo", "Redo"},
    {2, A_ROT_L, A_ROT_R, "Rotate L", "Rotate R"},
    {2, A_FLIP_H, A_FLIP_V, "Flip H", "Flip V"},
    {2, A_CROP, A_RESIZE, "Crop", "Resize"},
    {1, A_SMOOTH, 0, "Smooth resize", NULL},
    {0, 0, 0, "Adjust", NULL},
    {2, A_BRIGHT_DOWN, A_BRIGHT_UP, "Bright -", "Bright +"},
    {2, A_CONTRAST_DOWN, A_CONTRAST_UP, "Contrast -", "Contrast +"},
    {2, A_SAT_DOWN, A_SAT_UP, "Colour -", "Colour +"},
    {2, A_GRAY, A_INVERT, "Gray", "Invert"},
    {2, A_BLUR, A_SHARPEN, "Blur", "Sharpen"},
    {0, 0, 0, "Reduce colours", NULL},
    {1, A_COLORS_16, 0, "16 colours (4-bit)", NULL},
    {1, A_COLORS_256, 0, "256 colours (8-bit)", NULL},
    {1, A_COLORS_32K, 0, "32k colours (16-bit)", NULL},
    {0, 0, 0, "Save", NULL},
    {1, A_SAVE_BITS, 0, "Save bits", NULL},
    {2, A_SAVE, A_SAVE_COPY, "Save", "Save copy"}
};
#define ITEM_COUNT ((int)(sizeof(ITEMS) / sizeof(ITEMS[0])))

static const unsigned char PALETTE[16][4] = {
    {0, 0, 0, 255}, {255, 255, 255, 255}, {128, 128, 128, 255}, {192, 192, 192, 255},
    {220, 50, 50, 255}, {240, 140, 40, 255}, {240, 210, 60, 255}, {90, 190, 80, 255},
    {40, 160, 150, 255}, {60, 130, 220, 255}, {70, 70, 190, 255}, {160, 80, 200, 255},
    {230, 110, 170, 255}, {130, 80, 50, 255}, {60, 60, 60, 255}, {0, 0, 0, 0}
};

static int g_open = 0, g_dx, g_dy, g_dw = DEFAULT_W, g_dh = DEFAULT_H;
static ui_dialog_drag_t g_drag;
static ui_window_t g_win = UI_WINDOW_INIT(image_editor_is_open, image_editor_update, image_editor_draw);
static char g_path[1024];
static unsigned char *g_pix = NULL;
static int g_w = 0, g_h = 0, g_dirty = 0, g_colors = 0, g_bits = 32, g_save_bits = 32, g_smooth = 0;
static snapshot_t g_undo[UNDO_MAX], g_redo[UNDO_MAX];
static int g_undo_count = 0, g_redo_count = 0;
static window_texture_t *g_tex = NULL, *g_checker = NULL, *g_title_tex = NULL;
static int g_tex_dirty = 1, g_title_w, g_title_h;
static char g_title_cache[200];
static int g_tool = T_HAND, g_brush = 1;
static unsigned char g_color[4] = {0, 0, 0, 255};
static float g_zoom = 1.0f, g_pan_x = 0.0f, g_pan_y = 0.0f;
static int g_fit_pending = 1;
static int g_panel_scroll = 0, g_panel_drag = 0;
static int g_stroke = 0, g_last_ix = 0, g_last_iy = 0;
static int g_has_sel = 0, g_sel[4], g_sel_ax = 0, g_sel_ay = 0, g_selecting = 0;
static int g_panning = 0, g_last_mx = 0, g_last_my = 0;
static int g_pinch = 0;
static float g_pinch_d0 = 1.0f, g_pinch_zoom0 = 1.0f, g_pinch_ax = 0.0f, g_pinch_ay = 0.0f;
static int g_px, g_py, g_pw, g_ph, g_cx, g_cy, g_cw, g_ch, g_ry, g_by;
static char g_raw_path[1024];

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void free_snapshots(snapshot_t *list, int *count) {
    for (int i = 0; i < *count; i++) { free(list[i].px); list[i].px = NULL; }
    *count = 0;
}

static snapshot_t make_snapshot(void) {
    snapshot_t s = {NULL, g_w, g_h};
    s.px = malloc((size_t)g_w * (size_t)g_h * 4);
    if (s.px != NULL) memcpy(s.px, g_pix, (size_t)g_w * (size_t)g_h * 4);
    return s;
}

static size_t snapshot_bytes(void) {
    size_t total = 0;
    for (int i = 0; i < g_undo_count; i++) total += (size_t)g_undo[i].w * (size_t)g_undo[i].h * 4;
    return total;
}

static void push_undo(void) {
    snapshot_t s = make_snapshot();
    if (s.px == NULL) return;
    free_snapshots(g_redo, &g_redo_count);
    while (g_undo_count >= UNDO_MAX || (g_undo_count > 0 && snapshot_bytes() > UNDO_BYTES_MAX)) {
        free(g_undo[0].px);
        memmove(g_undo, g_undo + 1, sizeof(snapshot_t) * (size_t)(g_undo_count - 1));
        g_undo_count--;
    }
    g_undo[g_undo_count++] = s;
}

static void changed(void) {
    g_tex_dirty = 1;
    g_dirty = 1;
    g_colors = image_ops_count_colors(g_pix, g_w, g_h, 257);
}

static void clamp_pan(void) {
    float hw = (float)g_w * g_zoom * 0.5f, hh = (float)g_h * g_zoom * 0.5f;
    float lx = (float)g_cw * 0.5f + hw - 48.0f, ly = (float)g_ch * 0.5f + hh - 48.0f;
    if (lx < 0.0f) lx = 0.0f;
    if (ly < 0.0f) ly = 0.0f;
    if (g_pan_x > lx) g_pan_x = lx;
    if (g_pan_x < -lx) g_pan_x = -lx;
    if (g_pan_y > ly) g_pan_y = ly;
    if (g_pan_y < -ly) g_pan_y = -ly;
}

static void fit_view(void) {
    float zx = (float)(g_cw - 32) / (float)g_w, zy = (float)(g_ch - 32) / (float)g_h;
    g_zoom = zx < zy ? zx : zy;
    if (g_zoom > 16.0f) g_zoom = 16.0f;
    if (g_zoom < 0.05f) g_zoom = 0.05f;
    g_pan_x = g_pan_y = 0.0f;
}

static void to_image(float sx, float sy, float *ix, float *iy) {
    *ix = (sx - ((float)g_cx + (float)g_cw * 0.5f) - g_pan_x) / g_zoom + (float)g_w * 0.5f;
    *iy = (sy - ((float)g_cy + (float)g_ch * 0.5f) - g_pan_y) / g_zoom + (float)g_h * 0.5f;
}

static void zoom_at(float sx, float sy, float new_zoom) {
    float ix, iy;
    to_image(sx, sy, &ix, &iy);
    if (new_zoom < 0.05f) new_zoom = 0.05f;
    if (new_zoom > 64.0f) new_zoom = 64.0f;
    g_zoom = new_zoom;
    g_pan_x = sx - ((float)g_cx + (float)g_cw * 0.5f) - (ix - (float)g_w * 0.5f) * g_zoom;
    g_pan_y = sy - ((float)g_cy + (float)g_ch * 0.5f) - (iy - (float)g_h * 0.5f) * g_zoom;
    clamp_pan();
}

static void layout(int window_w, int window_h, int interactive) {
    ui_dialog_place(&g_drag, interactive, window_w, window_h, DEFAULT_W, DEFAULT_H, MIN_W, MIN_H, TITLEBAR_HEIGHT, 1, &g_dx, &g_dy, &g_dw, &g_dh);
    g_px = g_dx + 8;
    g_py = g_dy + TITLEBAR_HEIGHT + 8;
    g_pw = PANEL_W;
    g_ph = g_dh - TITLEBAR_HEIGHT - 16;
    int rx = g_px + g_pw + 8, rw = g_dx + g_dw - 8 - rx;
    g_ry = g_py;
    g_by = g_dy + g_dh - 8 - BOTTOM_H;
    g_cx = rx;
    g_cy = g_ry + TOP_H + 6;
    g_cw = rw;
    g_ch = g_by - 6 - g_cy;
    if (g_cw < 40) g_cw = 40;
    if (g_ch < 40) g_ch = 40;
}

static void free_visuals(void) {
    if (g_tex) { window_destroy_texture(g_tex); g_tex = NULL; }
    if (g_title_tex) { window_destroy_texture(g_title_tex); g_title_tex = NULL; }
    g_title_cache[0] = '\0';
}

static void reset_state(void) {
    free_visuals();
    free_snapshots(g_undo, &g_undo_count);
    free_snapshots(g_redo, &g_redo_count);
    free(g_pix);
    g_pix = NULL;
    g_dirty = 0;
    g_tool = T_HAND;
    g_has_sel = g_selecting = g_stroke = g_panning = g_pinch = 0;
    g_panel_scroll = 0;
    g_fit_pending = 1;
    g_tex_dirty = 1;
}

static int load_image(const char *path, int raw_w, int raw_h, int raw_psm) {
    int w = 0, h = 0;
    unsigned char *pixels = image_loader_editor_load(path, &w, &h, raw_w, raw_h, raw_psm);
    char name[200], line[320];
    path_utils_basename_copy(path, name, sizeof(name));
    if (pixels == NULL || w <= 0 || h <= 0) {
        free(pixels);
        const char *ext = path_utils_extension(path);
        if (ext != NULL && (strcasecmp(ext, "tif") == 0 || strcasecmp(ext, "tiff") == 0))
            snprintf(line, sizeof(line), "Cannot open %s: TIFF preview is not supported yet.", name);
        else
            snprintf(line, sizeof(line), "Cannot open %s: the file is damaged or its format is not supported.", name);
        output_log_error(line);
        return 0;
    }
    reset_state();
    g_pix = pixels;
    g_w = w;
    g_h = h;
    snprintf(g_path, sizeof(g_path), "%s", path);
    g_bits = image_writer_detect_bits(path);
    g_save_bits = g_bits;
    g_colors = image_ops_count_colors(g_pix, g_w, g_h, 257);
    ui_dialog_drag_reset(&g_drag);
    ui_scrollbar_cancel_touch();
    g_open = 1;
    ui_windows_show(&g_win);
    return 1;
}

static void on_raw_size(const char *text, void *user) {
    (void)user;
    int w = 0, h = 0;
    if (sscanf(text, "%d%*[xX* ]%d", &w, &h) != 2 || w <= 0 || h <= 0) { output_log_error("Enter the size like 256x256."); return; }
    struct stat st;
    long long size = stat(g_raw_path, &st) == 0 ? (long long)st.st_size : 0;
    long long pixels = (long long)w * (long long)h;
    int psm = size == pixels * 4 ? 0 : (size == pixels * 3 ? 1 : 2);
    load_image(g_raw_path, w, h, psm);
}

int image_editor_open(const char *path) {
    if (path == NULL) return 0;
    const char *ext = path_utils_extension(path);
    if (ext != NULL && strcasecmp(ext, "raw") == 0) {
        snprintf(g_raw_path, sizeof(g_raw_path), "%s", path);
        prompt_input_open(tr("Image size"), "256x256", tr("Open"), on_raw_size, NULL);
        return 1;
    }
    return load_image(path, 0, 0, 0);
}

int image_editor_is_open(void) { return g_open; }

static void do_close(const char *text, void *user) {
    (void)text;
    (void)user;
    g_open = 0;
    ui_scrollbar_cancel_touch();
}

static void request_close(void) {
    if (g_dirty) prompt_confirm_open(tr("Unsaved changes"), tr("Close the image without saving your edits?"), tr("Close"), 1, do_close, NULL);
    else do_close(NULL, NULL);
}

static void swap_buffer(unsigned char *pixels, int w, int h) {
    free(g_pix);
    g_pix = pixels;
    g_w = w;
    g_h = h;
    g_has_sel = 0;
    changed();
    fit_view();
}

static void on_resize(const char *text, void *user) {
    (void)user;
    int w = 0, h = 0;
    if (g_pix == NULL || sscanf(text, "%d%*[xX* ]%d", &w, &h) != 2 || w <= 0 || h <= 0 || w > 8192 || h > 8192) { output_log_error("Enter the new size like 128x128 (up to 8192)."); return; }
    unsigned char *out = image_ops_resize(g_pix, g_w, g_h, w, h, g_smooth);
    if (out == NULL) return;
    push_undo();
    swap_buffer(out, w, h);
}

static void on_hex(const char *text, void *user) {
    (void)user;
    const char *s = text[0] == '#' ? text + 1 : text;
    unsigned v[4] = {0, 0, 0, 255};
    size_t n = strlen(s);
    if (n != 6 && n != 8) return;
    for (size_t i = 0; i < n / 2; i++) {
        char pair[3] = {s[i * 2], s[i * 2 + 1], 0};
        char *end = NULL;
        v[i] = (unsigned)strtoul(pair, &end, 16);
        if (end == NULL || *end != '\0') return;
    }
    for (int i = 0; i < 4; i++) g_color[i] = (unsigned char)v[i];
}

static void reduce_colors(int bits) {
    char path[1500];
    rebax_decoded_image_t out;
    rebax_tim_encode_options_t options;
    const char *dir = rebax_temp_export_dir();
    if (g_pix == NULL || dir == NULL) return;
    rebax_fs_mkdir_p(dir);
    snprintf(path, sizeof(path), "%s/image_reduce.tim", dir);
    rebax_tim_encode_options_default(&options);
    options.dither = 1;
    rebax_tim1_format_t format = bits == 4 ? REBAX_TIM1_4BIT : (bits == 8 ? REBAX_TIM1_8BIT : REBAX_TIM1_16BIT);
    if (!rebax_tim_encode_file(path, g_pix, g_w, g_h, format, &options)) { output_log_error("Could not reduce the colours of this image."); return; }
    memset(&out, 0, sizeof(out));
    if (!rebax_tim_decode_file(path, &out) || out.rgba == NULL || out.width != g_w || out.height != g_h) {
        rebax_tim_decoded_free(&out);
        remove(path);
        output_log_error("Could not reduce the colours of this image.");
        return;
    }
    push_undo();
    memcpy(g_pix, out.rgba, (size_t)g_w * (size_t)g_h * 4);
    rebax_tim_decoded_free(&out);
    remove(path);
    changed();
}

static void save_image(int copy) {
    char path[1100], base[900], name[200], line[1300];
    const char *ext = path_utils_extension(g_path);
    if (g_pix == NULL) return;
    snprintf(path, sizeof(path), "%s", g_path);
    int writable = image_writer_can_write(path);
    char *dot = strrchr(path, '.');
    if (dot != NULL && (copy || !writable)) {
        snprintf(base, sizeof(base), "%.*s", (int)(dot - path), path);
        const char *out_ext = writable ? (ext != NULL ? ext : "png") : "png";
        snprintf(path, sizeof(path), "%s%s.%s", base, copy ? "_copy" : "", out_ext);
        for (int i = 2; copy && rebax_fs_exists(path) && i < 1000; i++) snprintf(path, sizeof(path), "%s_copy%d.%s", base, i, out_ext);
    }
    int bits = image_writer_is_indexed_format(path) ? g_save_bits : 32;
    path_utils_basename_copy(path, name, sizeof(name));
    if (!image_writer_write(path, g_pix, g_w, g_h, bits, 90)) {
        snprintf(line, sizeof(line), "Could not save %s.", name);
        output_log_error(line);
        return;
    }
    snprintf(line, sizeof(line), "Saved %s", name);
    output_log_push(line);
    if (!copy && strcmp(path, g_path) == 0) g_dirty = 0;
}

static void do_undo(void) {
    if (g_undo_count == 0) return;
    snapshot_t cur = make_snapshot();
    snapshot_t prev = g_undo[--g_undo_count];
    if (cur.px != NULL && g_redo_count < UNDO_MAX) g_redo[g_redo_count++] = cur; else free(cur.px);
    free(g_pix);
    g_pix = prev.px; g_w = prev.w; g_h = prev.h;
    g_has_sel = 0;
    changed();
}

static void do_redo(void) {
    if (g_redo_count == 0) return;
    snapshot_t cur = make_snapshot();
    snapshot_t next = g_redo[--g_redo_count];
    if (cur.px != NULL && g_undo_count < UNDO_MAX) g_undo[g_undo_count++] = cur; else free(cur.px);
    free(g_pix);
    g_pix = next.px; g_w = next.w; g_h = next.h;
    g_has_sel = 0;
    changed();
}

static void do_action(int id) {
    const int *rect = g_has_sel ? g_sel : NULL;
    if (g_pix == NULL) return;
    if (id >= T_HAND && id <= T_SELECT) { g_tool = id; return; }
    switch (id) {
        case A_UNDO: do_undo(); return;
        case A_REDO: do_redo(); return;
        case A_SMOOTH: g_smooth = !g_smooth; return;
        case A_SAVE: save_image(0); return;
        case A_SAVE_COPY: save_image(1); return;
        case A_SAVE_BITS: {
            static const int steps[5] = {4, 8, 16, 24, 32};
            int index = 0;
            for (int i = 0; i < 5; i++) if (steps[i] == g_save_bits) index = i;
            g_save_bits = steps[(index + 1) % 5];
            if (strcasecmp(path_utils_extension(g_path), "tim") == 0 && g_save_bits == 32) g_save_bits = 4;
            return;
        }
        case A_RESIZE: { char initial[40]; snprintf(initial, sizeof(initial), "%dx%d", g_w, g_h); prompt_input_open(tr("New size"), initial, tr("Resize"), on_resize, NULL); return; }
        case A_COLORS_16: reduce_colors(4); return;
        case A_COLORS_256: reduce_colors(8); return;
        case A_COLORS_32K: reduce_colors(16); return;
        default: break;
    }
    push_undo();
    switch (id) {
        case A_ROT_L: case A_ROT_R: {
            unsigned char *out = image_ops_rotate90(g_pix, g_w, g_h, id == A_ROT_R);
            if (out != NULL) swap_buffer(out, g_h, g_w);
            return;
        }
        case A_FLIP_H: image_ops_flip(g_pix, g_w, g_h, 1); break;
        case A_FLIP_V: image_ops_flip(g_pix, g_w, g_h, 0); break;
        case A_CROP: {
            unsigned char *out = g_has_sel ? image_ops_crop(g_pix, g_w, g_h, g_sel[0], g_sel[1], g_sel[2], g_sel[3]) : NULL;
            if (out == NULL) { free_snapshots(g_undo + g_undo_count - 1, &(int){1}); g_undo_count--; return; }
            swap_buffer(out, g_sel[2], g_sel[3]);
            return;
        }
        case A_BRIGHT_UP: image_ops_brightness(g_pix, g_w, g_h, rect, 16); break;
        case A_BRIGHT_DOWN: image_ops_brightness(g_pix, g_w, g_h, rect, -16); break;
        case A_CONTRAST_UP: image_ops_contrast(g_pix, g_w, g_h, rect, 1.15f); break;
        case A_CONTRAST_DOWN: image_ops_contrast(g_pix, g_w, g_h, rect, 0.87f); break;
        case A_SAT_UP: image_ops_saturation(g_pix, g_w, g_h, rect, 1.25f); break;
        case A_SAT_DOWN: image_ops_saturation(g_pix, g_w, g_h, rect, 0.8f); break;
        case A_GRAY: image_ops_grayscale(g_pix, g_w, g_h, rect); break;
        case A_INVERT: image_ops_invert(g_pix, g_w, g_h, rect); break;
        case A_BLUR: image_ops_blur(g_pix, g_w, g_h, rect); break;
        case A_SHARPEN: image_ops_sharpen(g_pix, g_w, g_h, rect); break;
        default: free(g_undo[--g_undo_count].px); return;
    }
    changed();
}

static int action_enabled(int id) {
    if (id == A_UNDO) return g_undo_count > 0;
    if (id == A_REDO) return g_redo_count > 0;
    if (id == A_CROP) return g_has_sel;
    return 1;
}

static const char *item_text(int id, const char *label, char *buffer, size_t size) {
    if (id == A_SMOOTH) { snprintf(buffer, size, "%s: %s", tr("Smooth resize"), g_smooth ? tr("On") : tr("Off")); return buffer; }
    if (id == A_SAVE_BITS) { snprintf(buffer, size, "%s: %d", tr("Save bits"), g_save_bits); return buffer; }
    return tr(label);
}

static int panel_visible_item(const item_t *item) {
    if (item->id == A_SAVE_BITS && !image_writer_is_indexed_format(g_path)) return 0;
    return 1;
}

static int panel_content_height(void) {
    int y = 0;
    for (int i = 0; i < ITEM_COUNT; i++) {
        if (!panel_visible_item(&ITEMS[i])) continue;
        y += ITEMS[i].kind == 0 ? 24 : BTN_H + GAP;
    }
    return y + 4;
}

static int panel_walk(int draw) {
    int x = g_px, w = g_pw - UI_SCROLLBAR_WIDTH - 4, y = g_py - g_panel_scroll;
    int mx = window_mouse_x(), my = window_mouse_y();
    char text[96];
    for (int i = 0; i < ITEM_COUNT; i++) {
        const item_t *it = &ITEMS[i];
        if (!panel_visible_item(it)) continue;
        if (it->kind == 0) {
            if (draw && y + 20 > g_py && y < g_py + g_ph) ui_kit_text(tr(it->label), 11, x + 2, y + 6, UI_RGB(UI_COLOR_TEXT_FAINT));
            y += 24;
            continue;
        }
        int count = it->kind == 2 ? 2 : 1, bw = (w - (count - 1) * GAP) / count;
        for (int k = 0; k < count; k++) {
            int id = k == 0 ? it->id : it->id2, bx = x + k * (bw + GAP);
            const char *label = k == 0 ? it->label : it->label2;
            if (draw) {
                if (y + BTN_H > g_py && y < g_py + g_ph) {
                    int active = id == g_tool || (id == A_SMOOTH && g_smooth);
                    ui_kit_button(item_text(id, label, text, sizeof(text)), bx, y, bw, BTN_H, action_enabled(id), active);
                }
            } else if (window_mouse_left_just_pressed() && ui_point_in_rect(mx, my, bx, y, bw, BTN_H) && ui_point_in_rect(mx, my, g_px, g_py, g_pw, g_ph) && action_enabled(id)) {
                do_action(id);
                return 1;
            }
        }
        y += BTN_H + GAP;
    }
    return 0;
}

static void top_row_rects(int *swatch_x, int *color_x, int *hex_x, int *brush_x) {
    *swatch_x = g_cx;
    *color_x = g_cx + 16 * 22 + 12;
    *hex_x = *color_x + 40;
    *brush_x = *hex_x + 34;
}

static int top_row_click(int mx, int my) {
    int sx, cx, hx, bx;
    top_row_rects(&sx, &cx, &hx, &bx);
    for (int i = 0; i < 16; i++)
        if (ui_point_in_rect(mx, my, sx + i * 22, g_ry + 7, 20, 20)) { memcpy(g_color, PALETTE[i], 4); if (g_tool == T_PICK || g_tool == T_HAND) g_tool = T_PENCIL; return 1; }
    if (ui_point_in_rect(mx, my, hx, g_ry + 4, 30, 26)) {
        char initial[16];
        snprintf(initial, sizeof(initial), "#%02X%02X%02X", g_color[0], g_color[1], g_color[2]);
        prompt_input_open(tr("Colour (hex)"), initial, tr("OK"), on_hex, NULL);
        return 1;
    }
    static const int sizes[4] = {1, 2, 4, 8};
    for (int i = 0; i < 4; i++)
        if (ui_point_in_rect(mx, my, bx + i * 30, g_ry + 4, 26, 26)) { g_brush = sizes[i]; return 1; }
    return 0;
}

static void bar_rects(int *minus, int *label, int *plus, int *fit, int *one) {
    *minus = g_cx;
    *label = g_cx + 32;
    *plus = g_cx + 32 + 62;
    *fit = g_cx + 32 + 62 + 32 + 4;
    *one = *fit + 46;
}

static int bar_click(int mx, int my) {
    int minus, label, plus, fit, one;
    bar_rects(&minus, &label, &plus, &fit, &one);
    float cx = (float)g_cx + (float)g_cw * 0.5f + g_pan_x * 0 , cy = (float)g_cy + (float)g_ch * 0.5f;
    if (ui_point_in_rect(mx, my, minus, g_by + 3, 28, 28)) { zoom_at(cx - g_pan_x * 0 + g_pan_x, cy + g_pan_y, g_zoom / 1.25f); return 1; }
    if (ui_point_in_rect(mx, my, plus, g_by + 3, 28, 28)) { zoom_at(cx - g_pan_x * 0 + g_pan_x, cy + g_pan_y, g_zoom * 1.25f); return 1; }
    if (ui_point_in_rect(mx, my, fit, g_by + 3, 42, 28)) { fit_view(); return 1; }
    if (ui_point_in_rect(mx, my, one, g_by + 3, 42, 28)) { g_zoom = 1.0f; g_pan_x = g_pan_y = 0.0f; return 1; }
    return 0;
}

static void canvas_input(void) {
    int mx = window_mouse_x(), my = window_mouse_y();
    int inside = ui_point_in_rect(mx, my, g_cx, g_cy, g_cw, g_ch);
    if (window_touch_count() == 2) {
        int x1, y1, x2, y2;
        window_touch_point(0, &x1, &y1);
        window_touch_point(1, &x2, &y2);
        float d = sqrtf((float)((x1 - x2) * (x1 - x2) + (y1 - y2) * (y1 - y2)));
        float mxp = (float)(x1 + x2) * 0.5f, myp = (float)(y1 + y2) * 0.5f;
        if (!g_pinch) {
            g_pinch = 1;
            g_pinch_d0 = d < 1.0f ? 1.0f : d;
            g_pinch_zoom0 = g_zoom;
            to_image(mxp, myp, &g_pinch_ax, &g_pinch_ay);
        } else {
            g_zoom = g_pinch_zoom0 * d / g_pinch_d0;
            if (g_zoom < 0.05f) g_zoom = 0.05f;
            if (g_zoom > 64.0f) g_zoom = 64.0f;
            g_pan_x = mxp - ((float)g_cx + (float)g_cw * 0.5f) - (g_pinch_ax - (float)g_w * 0.5f) * g_zoom;
            g_pan_y = myp - ((float)g_cy + (float)g_ch * 0.5f) - (g_pinch_ay - (float)g_h * 0.5f) * g_zoom;
            clamp_pan();
        }
        g_stroke = g_selecting = g_panning = 0;
        return;
    }
    g_pinch = 0;
    int wheel = window_mouse_wheel_delta();
    if (wheel && inside) zoom_at((float)mx, (float)my, g_zoom * (wheel > 0 ? 1.2f : 1.0f / 1.2f));
    float fx, fy;
    to_image((float)mx, (float)my, &fx, &fy);
    int ix = (int)floorf(fx), iy = (int)floorf(fy);
    int pan_button = window_mouse_middle_down() || window_mouse_right_down();
    if (!g_panning && !g_stroke && !g_selecting && inside && ((window_mouse_left_just_pressed() && g_tool == T_HAND) || window_mouse_middle_just_pressed() || window_mouse_right_just_pressed())) {
        g_panning = 1;
        g_last_mx = mx;
        g_last_my = my;
    }
    if (g_panning) {
        if (window_mouse_left_down() || pan_button) {
            g_pan_x += (float)(mx - g_last_mx);
            g_pan_y += (float)(my - g_last_my);
            g_last_mx = mx;
            g_last_my = my;
            clamp_pan();
        } else g_panning = 0;
        return;
    }
    if (inside && window_mouse_left_just_pressed() && !g_stroke && !g_selecting) {
        if (g_tool == T_PENCIL || g_tool == T_ERASER) {
            static const unsigned char clear[4] = {0, 0, 0, 0};
            push_undo();
            image_ops_dot(g_pix, g_w, g_h, ix, iy, g_brush, g_tool == T_ERASER ? clear : g_color);
            g_stroke = 1;
            g_last_ix = ix;
            g_last_iy = iy;
            g_tex_dirty = 1;
            g_dirty = 1;
        } else if (g_tool == T_FILL && ix >= 0 && iy >= 0 && ix < g_w && iy < g_h) {
            push_undo();
            image_ops_fill(g_pix, g_w, g_h, ix, iy, g_color, 24);
            changed();
        } else if (g_tool == T_PICK && ix >= 0 && iy >= 0 && ix < g_w && iy < g_h) {
            memcpy(g_color, g_pix + ((size_t)iy * (size_t)g_w + (size_t)ix) * 4, 4);
            g_tool = T_PENCIL;
        } else if (g_tool == T_SELECT) {
            g_selecting = 1;
            g_sel_ax = clampi(ix, 0, g_w - 1);
            g_sel_ay = clampi(iy, 0, g_h - 1);
            g_has_sel = 0;
        }
    }
    if (g_stroke) {
        if (window_mouse_left_down()) {
            static const unsigned char clear[4] = {0, 0, 0, 0};
            if (ix != g_last_ix || iy != g_last_iy) {
                image_ops_line(g_pix, g_w, g_h, g_last_ix, g_last_iy, ix, iy, g_brush, g_tool == T_ERASER ? clear : g_color);
                g_last_ix = ix;
                g_last_iy = iy;
                g_tex_dirty = 1;
            }
        } else { g_stroke = 0; changed(); }
    }
    if (g_selecting) {
        if (window_mouse_left_down()) {
            int cx = clampi(ix, 0, g_w - 1), cy = clampi(iy, 0, g_h - 1);
            g_sel[0] = cx < g_sel_ax ? cx : g_sel_ax;
            g_sel[1] = cy < g_sel_ay ? cy : g_sel_ay;
            g_sel[2] = abs(cx - g_sel_ax) + 1;
            g_sel[3] = abs(cy - g_sel_ay) + 1;
            g_has_sel = g_sel[2] > 1 || g_sel[3] > 1;
        } else g_selecting = 0;
    }
}

void image_editor_update(int window_w, int window_h) {
    if (!g_open) return;
    if (prompt_is_open()) return;
    layout(window_w, window_h, 1);
    if (g_fit_pending && g_pix != NULL) { fit_view(); g_fit_pending = 0; }
    int mx = window_mouse_x(), my = window_mouse_y();
    ui_scrollbar_update(&g_panel_scroll, &g_panel_drag, g_px, g_pw, g_py, g_ph, panel_content_height(), BTN_H);
    if (window_key_just_pressed_escape()) { if (g_has_sel) g_has_sel = 0; else request_close(); return; }
    if (window_mouse_left_just_pressed() &&
        ui_dialog_close_button_hit(mx, my, g_dx + g_dw - 16 - CLOSE_BTN_SIZE, g_dy + (TITLEBAR_HEIGHT - CLOSE_BTN_SIZE) / 2, CLOSE_BTN_SIZE)) { request_close(); return; }
    if (window_key_just_pressed_undo()) do_undo();
    if (window_key_just_pressed_redo()) do_redo();
    if (window_key_just_pressed_save()) save_image(0);
    if (window_key_just_pressed_f()) fit_view();
    if (window_mouse_left_just_pressed()) {
        if (panel_walk(0)) return;
        if (ui_point_in_rect(mx, my, g_cx, g_ry, g_cw, TOP_H) && top_row_click(mx, my)) return;
        if (bar_click(mx, my)) return;
    }
    if (g_pix != NULL) canvas_input();
}

static void draw_checker_and_image(void) {
    int iw = (int)((float)g_w * g_zoom + 0.5f), ih = (int)((float)g_h * g_zoom + 0.5f);
    if (iw < 1) iw = 1;
    if (ih < 1) ih = 1;
    int ox = g_cx + g_cw / 2 + (int)g_pan_x - iw / 2, oy = g_cy + g_ch / 2 + (int)g_pan_y - ih / 2;
    int x0 = ox > g_cx ? ox : g_cx, y0 = oy > g_cy ? oy : g_cy;
    int x1 = ox + iw < g_cx + g_cw ? ox + iw : g_cx + g_cw, y1 = oy + ih < g_cy + g_ch ? oy + ih : g_cy + g_ch;
    if (x1 <= x0 || y1 <= y0) return;
    window_set_clip_rect(x0, y0, x1 - x0, y1 - y0);
    if (g_checker != NULL)
        for (int ty = oy; ty < oy + ih; ty += 64)
            for (int tx = ox; tx < ox + iw; tx += 64) {
                if (tx + 64 < x0 || tx > x1 || ty + 64 < y0 || ty > y1) continue;
                window_draw_texture(g_checker, tx, ty, 64, 64);
            }
    if (g_tex != NULL) window_draw_texture(g_tex, ox, oy, iw, ih);
    if (g_zoom >= 8.0f) {
        for (int gx = 0; gx <= g_w; gx++) { int sx = ox + (int)((float)gx * g_zoom); if (sx >= x0 && sx <= x1) window_fill_rect(sx, y0, 1, y1 - y0, 0x5A, 0x62, 0x70); }
        for (int gy = 0; gy <= g_h; gy++) { int sy = oy + (int)((float)gy * g_zoom); if (sy >= y0 && sy <= y1) window_fill_rect(x0, sy, x1 - x0, 1, 0x5A, 0x62, 0x70); }
    }
    if (g_has_sel) {
        int sx = ox + (int)((float)g_sel[0] * g_zoom), sy = oy + (int)((float)g_sel[1] * g_zoom);
        int sw = (int)((float)g_sel[2] * g_zoom), sh = (int)((float)g_sel[3] * g_zoom);
        window_fill_rect(sx, sy, sw, 2, 0xFF, 0xFF, 0xFF);
        window_fill_rect(sx, sy + sh - 2, sw, 2, 0xFF, 0xFF, 0xFF);
        window_fill_rect(sx, sy, 2, sh, 0xFF, 0xFF, 0xFF);
        window_fill_rect(sx + sw - 2, sy, 2, sh, 0xFF, 0xFF, 0xFF);
        window_fill_rect(sx + 2, sy + 2, sw - 4, 1, 0x2A, 0x6F, 0x97);
    }
    window_clear_clip_rect();
}

static void ensure_visuals(void) {
    if (g_checker == NULL) {
        static unsigned char tile[64 * 64 * 4];
        for (int y = 0; y < 64; y++)
            for (int x = 0; x < 64; x++) {
                int light = ((x / 8) + (y / 8)) & 1;
                unsigned char *p = tile + ((size_t)y * 64 + (size_t)x) * 4;
                p[0] = light ? 0x46 : 0x36; p[1] = light ? 0x4D : 0x3C; p[2] = light ? 0x58 : 0x46; p[3] = 255;
            }
        g_checker = window_create_texture(tile, 64, 64);
        window_texture_set_nearest(g_checker);
    }
    if (g_tex_dirty && g_pix != NULL) {
        if (g_tex) window_destroy_texture(g_tex);
        g_tex = window_create_texture(g_pix, g_w, g_h);
        window_texture_set_nearest(g_tex);
        g_tex_dirty = 0;
    }
    char name[200], title[260];
    path_utils_basename_copy(g_path, name, sizeof(name));
    snprintf(title, sizeof(title), "%s%s", name, g_dirty ? " *" : "");
    if (strcmp(title, g_title_cache) != 0) {
        if (g_title_tex) window_destroy_texture(g_title_tex);
        g_title_tex = ui_make_text_texture(title, FONT_WEIGHT_BOLD, 16, &g_title_w, &g_title_h);
        snprintf(g_title_cache, sizeof(g_title_cache), "%s", title);
    }
}

void image_editor_draw(int window_w, int window_h) {
    if (!g_open) return;
    layout(window_w, window_h, 0);
    ensure_visuals();
    ui_dialog_draw_backdrop(window_w, window_h);
    ui_dialog_draw_frame(g_dx, g_dy, g_dw, g_dh);
    ui_dialog_draw_title_left(g_title_tex, g_title_w, g_title_h, g_dx, g_dy, TITLEBAR_HEIGHT, 16);
    ui_dialog_draw_close_button(g_dx + g_dw - 16 - CLOSE_BTN_SIZE, g_dy + (TITLEBAR_HEIGHT - CLOSE_BTN_SIZE) / 2, CLOSE_BTN_SIZE);
    window_fill_rect(g_dx + 1, g_dy + TITLEBAR_HEIGHT, g_dw - 2, 1, UI_RGB(UI_COLOR_SURFACE_BORDER));
    window_fill_rect(g_px + g_pw + 3, g_py, 1, g_ph, UI_RGB(UI_COLOR_SURFACE_BORDER));
    window_set_clip_rect(g_px, g_py, g_pw, g_ph);
    panel_walk(1);
    window_clear_clip_rect();
    ui_scrollbar_draw(g_panel_scroll, g_px, g_pw, g_py, g_ph, panel_content_height());

    int sx, cx, hx, bx;
    top_row_rects(&sx, &cx, &hx, &bx);
    for (int i = 0; i < 16; i++) {
        window_fill_rect(sx + i * 22, g_ry + 7, 20, 20, PALETTE[i][0], PALETTE[i][1], PALETTE[i][2]);
        if (PALETTE[i][3] == 0) ui_kit_text("x", 12, sx + i * 22 + 6, g_ry + 9, UI_RGB(UI_COLOR_TEXT_PRIMARY));
        if (memcmp(PALETTE[i], g_color, 4) == 0) ui_kit_outline(sx + i * 22 - 1, g_ry + 6, 22, 22, 0, 255, 255, 255);
    }
    window_fill_rect(cx, g_ry + 4, 32, 26, UI_RGB(UI_COLOR_SURFACE_CONTROL));
    window_fill_rect(cx + 2, g_ry + 6, 28, 22, g_color[0], g_color[1], g_color[2]);
    ui_kit_button("#", hx, g_ry + 4, 30, 26, 1, 0);
    static const int sizes[4] = {1, 2, 4, 8};
    for (int i = 0; i < 4; i++) {
        char label[8];
        snprintf(label, sizeof(label), "%d", sizes[i]);
        ui_kit_button(label, bx + i * 30, g_ry + 4, 26, 26, 1, g_brush == sizes[i]);
    }

    window_fill_rect(g_cx - 1, g_cy - 1, g_cw + 2, g_ch + 2, UI_RGB(UI_COLOR_SURFACE_BORDER));
    window_fill_rect(g_cx, g_cy, g_cw, g_ch, UI_RGB(UI_COLOR_SURFACE_BASE));
    window_set_clip_rect(g_cx, g_cy, g_cw, g_ch);
    if (g_pix != NULL) draw_checker_and_image();
    int mx = window_mouse_x(), my = window_mouse_y();
    if ((g_tool == T_PENCIL || g_tool == T_ERASER) && ui_point_in_rect(mx, my, g_cx, g_cy, g_cw, g_ch)) {
        float fx, fy;
        to_image((float)mx, (float)my, &fx, &fy);
        int px = (int)floorf(fx) - g_brush / 2, py = (int)floorf(fy) - g_brush / 2;
        float ox = (float)g_cx + (float)g_cw * 0.5f + g_pan_x - (float)g_w * g_zoom * 0.5f, oy = (float)g_cy + (float)g_ch * 0.5f + g_pan_y - (float)g_h * g_zoom * 0.5f;
        ui_kit_outline((int)(ox + (float)px * g_zoom), (int)(oy + (float)py * g_zoom), (int)((float)g_brush * g_zoom) + 1, (int)((float)g_brush * g_zoom) + 1, 0, 255, 255, 255);
    }
    window_clear_clip_rect();

    int minus, label, plus, fit, one;
    bar_rects(&minus, &label, &plus, &fit, &one);
    ui_kit_button("-", minus, g_by + 3, 28, 28, 1, 0);
    ui_kit_button("+", plus, g_by + 3, 28, 28, 1, 0);
    ui_kit_button(tr("Fit"), fit, g_by + 3, 42, 28, 1, 0);
    ui_kit_button("1:1", one, g_by + 3, 42, 28, 1, 0);
    char text[200];
    snprintf(text, sizeof(text), "%d%%", (int)(g_zoom * 100.0f + 0.5f));
    ui_kit_text(text, 12, label + 8, g_by + 10, UI_RGB(UI_COLOR_TEXT_PRIMARY));
    float fx, fy;
    to_image((float)mx, (float)my, &fx, &fy);
    int ix = (int)floorf(fx), iy = (int)floorf(fy);
    char pixel[64] = "";
    if (g_pix != NULL && ix >= 0 && iy >= 0 && ix < g_w && iy < g_h && ui_point_in_rect(mx, my, g_cx, g_cy, g_cw, g_ch)) {
        const unsigned char *p = g_pix + ((size_t)iy * (size_t)g_w + (size_t)ix) * 4;
        snprintf(pixel, sizeof(pixel), "   (%d, %d)  #%02X%02X%02X%02X", ix, iy, p[0], p[1], p[2], p[3]);
    }
    char colors[32];
    if (g_colors >= 257) snprintf(colors, sizeof(colors), "256+");
    else snprintf(colors, sizeof(colors), "%d", g_colors);
    snprintf(text, sizeof(text), "%d x %d   %s: %s   %s: %d%s", g_w, g_h, tr("Colours"), colors, tr("Bits"), g_bits, pixel);
    window_set_clip_rect(one + 52, g_by, g_cx + g_cw - one - 52, BOTTOM_H);
    ui_kit_text(text, 12, one + 56, g_by + 10, UI_RGB(UI_COLOR_TEXT_MUTED));
    window_clear_clip_rect();
}

void image_editor_shutdown(void) {
    reset_state();
    if (g_checker) { window_destroy_texture(g_checker); g_checker = NULL; }
    g_open = 0;
}
