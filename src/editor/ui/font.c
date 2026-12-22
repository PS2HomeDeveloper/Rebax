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
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb/truetype.h"

#include "editor/ui/font.h"
#include "editor/ui/text_shaping.h"

#include "filesystem/resource_file.h"

enum { FACE_REGULAR, FACE_BOLD, FACE_MONO, FACE_ARABIC, FACE_ARABIC_BOLD, FACE_COUNT };

typedef struct {
    unsigned char *data;
    stbtt_fontinfo info;
    int ok;
    int ink_ready;
    int ink_top;
    int ink_bottom;
} face_t;

static const char *const g_face_files[FACE_COUNT] = {
    "fonts/SpaceGrotesk-Regular.ttf",
    "fonts/SpaceGrotesk-Bold.ttf",
    "fonts/JetBrainsMono-Regular.ttf",
    "fonts/NotoSansArabic-Regular.ttf",
    "fonts/NotoSansArabic-Bold.ttf"
};

static face_t g_faces[FACE_COUNT];
static int g_initialized = 0;

int font_init(void) {
    if (g_initialized) return 1;
    for (int i = 0; i < FACE_COUNT; i++) {
        if (g_faces[i].ok) continue;
        if (!g_faces[i].data) g_faces[i].data = resource_file_read(g_face_files[i], NULL);
        if (g_faces[i].data &&
            stbtt_InitFont(&g_faces[i].info, g_faces[i].data, stbtt_GetFontOffsetForIndex(g_faces[i].data, 0))) {
            g_faces[i].ok = 1;
        }
    }
    if (!g_faces[FACE_REGULAR].ok || !g_faces[FACE_BOLD].ok) return 0;
    g_initialized = 1;
    return 1;
}

#define FONT_SIZE_BOOST 4
static float g_scale = 1.0f;
void font_set_scale(float scale) { g_scale = scale < 0.5f ? 0.5f : scale; }
float font_get_scale(void) { return g_scale; }
static int scaled_px(int pixel_size) { return (int)((pixel_size + FONT_SIZE_BOOST) * g_scale + 0.5f); }

static int primary_face(font_weight_t weight) {
    if (weight == FONT_WEIGHT_BOLD) return FACE_BOLD;
    if (weight == FONT_WEIGHT_MONO && g_faces[FACE_MONO].ok) return FACE_MONO;
    return FACE_REGULAR;
}

static int fallback_face(font_weight_t weight) {
    int f = weight == FONT_WEIGHT_BOLD ? FACE_ARABIC_BOLD : FACE_ARABIC;
    if (!g_faces[f].ok) f = FACE_ARABIC;
    return g_faces[f].ok ? f : -1;
}

typedef struct {
    int face;
    int glyph;
    int src;
    float advance;
    float kern;
    int rtl;
    int cp;
} glyph_t;

typedef struct {
    glyph_t *glyphs;
    int count;
    int width;
    float fwidth;
    int ascent;
    int descent;
    int fallback_used;
} layout_t;


static void face_ink_extent(face_t *face) {
    int top = 0, bottom = 0;
    if (face->ink_ready) return;
    for (int cp = 0x0621; cp <= 0xFEFC; cp++) {
        int x0, y0, x1, y1;
        if (cp > 0x064A && cp < 0xFE80) { cp = 0xFE7F; continue; }
        if (stbtt_FindGlyphIndex(&face->info, cp) == 0) continue;
        if (!stbtt_GetCodepointBox(&face->info, cp, &x0, &y0, &x1, &y1)) continue;
        if (y1 > top) top = y1;
        if (y0 < bottom) bottom = y0;
    }
    face->ink_top = top;
    face->ink_bottom = -bottom;
    face->ink_ready = 1;
}

static void line_extent(int pf, int ff, float pscale, float fscale, int *ascent, int *descent) {
    int a, d, g;
    stbtt_GetFontVMetrics(&g_faces[pf].info, &a, &d, &g);
    *ascent = (int)(a * pscale);
    *descent = (int)(-d * pscale);
    if (ff >= 0) {
        int fa, fd;
        face_ink_extent(&g_faces[ff]);
        fa = (int)(g_faces[ff].ink_top * fscale + 0.999f);
        fd = (int)(g_faces[ff].ink_bottom * fscale + 0.999f);
        if (fa > *ascent) *ascent = fa;
        if (fd > *descent) *descent = fd;
    }
}

static void layout_free(layout_t *l) {
    free(l->glyphs);
    l->glyphs = NULL;
    l->count = 0;
}

static int layout_build(const char *text, font_weight_t weight, int pixel_size, layout_t *out) {
    memset(out, 0, sizeof(*out));
    int len = (int)strlen(text);
    text_cp_t stack_cps[256];
    text_cp_t *cps = len <= 256 ? stack_cps : (text_cp_t *)malloc((size_t)len * sizeof(text_cp_t));
    if (cps == NULL) return 0;
    int n = text_decode_utf8(text, len, cps);
    if (text_has_rtl(cps, n)) n = text_shape_and_reorder(cps, n);

    int pf = primary_face(weight);
    int ff = fallback_face(weight);
    stbtt_fontinfo *pinfo = &g_faces[pf].info;
    float pscale = stbtt_ScaleForPixelHeight(pinfo, (float)pixel_size);
    float em_px = pscale / stbtt_ScaleForMappingEmToPixels(pinfo, 1.0f);
    float fscale = ff >= 0 ? stbtt_ScaleForMappingEmToPixels(&g_faces[ff].info, em_px) : 0.0f;

    out->glyphs = (glyph_t *)calloc((size_t)(n > 0 ? n : 1), sizeof(glyph_t));
    if (out->glyphs == NULL) { if (cps != stack_cps) free(cps); return 0; }

    line_extent(pf, ff, pscale, fscale, &out->ascent, &out->descent);

    for (int i = 0; i < n; i++) {
        int cp = cps[i].cp;
        int face = pf;
        int g = stbtt_FindGlyphIndex(pinfo, cp);
        if (g == 0 && ff >= 0 && cp >= 0x80) {
            int g2 = stbtt_FindGlyphIndex(&g_faces[ff].info, cp);
            if (g2 != 0) { face = ff; g = g2; }
        }
        float sc = face == pf ? pscale : fscale;
        int adv, lsb;
        stbtt_GetGlyphHMetrics(&g_faces[face].info, g, &adv, &lsb);
        out->glyphs[i].face = face;
        out->glyphs[i].glyph = g;
        out->glyphs[i].src = cps[i].src;
        out->glyphs[i].cp = cp;
        out->glyphs[i].advance = adv * sc;
        if (face != pf) out->fallback_used = 1;
        if (i > 0 && out->glyphs[i - 1].face == face && face == pf && cp < 0x0590) {
            out->glyphs[i - 1].kern = stbtt_GetGlyphKernAdvance(pinfo, out->glyphs[i - 1].glyph, g) * pscale;
        }
        out->fwidth += out->glyphs[i].advance + out->glyphs[i].kern;
    }
    out->width = (int)ceilf(out->fwidth);
    out->count = n;
    if (cps != stack_cps) free(cps);
    return 1;
}

static float face_scale(const layout_t *l, int face, int pf, float pscale, float fscale) {
    (void)l;
    return face == pf ? pscale : fscale;
}

static font_text_image_t font_render_text_internal(const char *text, font_weight_t weight,
                                                    int pixel_size,
                                                    const unsigned char *rgb_by_byte) {
    font_text_image_t out = {0};
    if (!g_initialized || text == NULL || pixel_size <= 0) return out;
    pixel_size = scaled_px(pixel_size);

    layout_t layout;
    if (!layout_build(text, weight, pixel_size, &layout)) return out;

    int pf = primary_face(weight);
    int ff = fallback_face(weight);
    stbtt_fontinfo *pinfo = &g_faces[pf].info;
    float pscale = stbtt_ScaleForPixelHeight(pinfo, (float)pixel_size);
    float em_px = pscale / stbtt_ScaleForMappingEmToPixels(pinfo, 1.0f);
    float fscale = ff >= 0 ? stbtt_ScaleForMappingEmToPixels(&g_faces[ff].info, em_px) : 0.0f;

    int baseline = layout.ascent;
    int total_height = layout.ascent + layout.descent + 1;
    int total_width = layout.width > 0 ? layout.width : 1;

    out.width = total_width;
    out.height = total_height;
    out.pixels = (unsigned char *)calloc((size_t)out.width * (size_t)out.height * 4, 1);
    if (out.pixels == NULL) {
        out.width = out.height = 0;
        layout_free(&layout);
        return out;
    }

    float pen = 0.0f;
    for (int i = 0; i < layout.count; i++) {
        glyph_t *g = &layout.glyphs[i];
        float sc = face_scale(&layout, g->face, pf, pscale, fscale);
        int gw, gh, gx, gy;
        int pen_i = (int)floorf(pen);
        unsigned char *bitmap = stbtt_GetGlyphBitmapSubpixel(&g_faces[g->face].info, sc, sc, pen - (float)pen_i, 0.0f, g->glyph, &gw, &gh, &gx, &gy);
        if (bitmap != NULL) {
            int draw_x = pen_i + gx;
            int draw_y = baseline + gy;
            for (int y = 0; y < gh; y++) {
                for (int x = 0; x < gw; x++) {
                    int px = draw_x + x;
                    int py = draw_y + y;
                    if (px < 0 || px >= out.width || py < 0 || py >= out.height) continue;
                    unsigned char alpha = bitmap[y * gw + x];
                    unsigned char *dst = &out.pixels[(py * out.width + px) * 4];
                    if (alpha < dst[3]) continue;
                    dst[0] = rgb_by_byte ? rgb_by_byte[g->src * 3] : 255;
                    dst[1] = rgb_by_byte ? rgb_by_byte[g->src * 3 + 1] : 255;
                    dst[2] = rgb_by_byte ? rgb_by_byte[g->src * 3 + 2] : 255;
                    dst[3] = alpha;
                }
            }
            stbtt_FreeBitmap(bitmap, NULL);
        }
        pen += g->advance + g->kern;
    }
    layout_free(&layout);

    out.px_w = out.width;
    out.px_h = out.height;
    out.width = (int)(out.px_w / g_scale + 0.999f);
    out.height = (int)(out.px_h / g_scale + 0.999f);
    return out;
}

font_text_image_t font_render_text(const char *text, font_weight_t weight, int pixel_size) {
    return font_render_text_internal(text, weight, pixel_size, NULL);
}

font_text_image_t font_render_text_colored(const char *text, font_weight_t weight,
                                            int pixel_size, const unsigned char *rgb_by_byte) {
    return font_render_text_internal(text, weight, pixel_size, rgb_by_byte);
}

int font_measure_text(const char *text, font_weight_t weight, int pixel_size) {
    if (!g_initialized || text == NULL || pixel_size <= 0) return 0;
    layout_t layout;
    if (!layout_build(text, weight, scaled_px(pixel_size), &layout)) return 0;
    int total = layout.width;
    layout_free(&layout);
    return (int)(total / g_scale + 0.5f);
}

int font_line_height(font_weight_t weight, int pixel_size) {
    if (!g_initialized || pixel_size <= 0) return 0;
    int px = scaled_px(pixel_size);
    int pf = primary_face(weight);
    int ff = fallback_face(weight);
    stbtt_fontinfo *pinfo = &g_faces[pf].info;
    float pscale = stbtt_ScaleForPixelHeight(pinfo, (float)px);
    float em_px = pscale / stbtt_ScaleForMappingEmToPixels(pinfo, 1.0f);
    int asc, desc;
    float fscale = ff >= 0 ? stbtt_ScaleForMappingEmToPixels(&g_faces[ff].info, em_px) : 0.0f;
    line_extent(pf, ff, pscale, fscale, &asc, &desc);
    return (int)((asc + desc + 1) / g_scale + 0.999f);
}

static void glyph_edges(const layout_t *l, float *left, float *right) {
    float x = 0.0f;
    for (int i = 0; i < l->count; i++) {
        left[i] = x;
        x += l->glyphs[i].advance + l->glyphs[i].kern;
        right[i] = x;
    }
    for (int i = 0; i < l->count; i++) {
        int rtl = 0;
        if (i + 1 < l->count && l->glyphs[i + 1].src < l->glyphs[i].src) rtl = 1;
        else if (i > 0 && l->glyphs[i - 1].src > l->glyphs[i].src) rtl = 1;
        if (!rtl) { int c = l->glyphs[i].cp; rtl = (c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF); }
        l->glyphs[i].rtl = rtl;
    }
}

static float layout_caret(const layout_t *l, const float *left, const float *right, int byte_index) {
    int next = -1, last = -1;
    for (int i = 0; i < l->count; i++) {
        int s = l->glyphs[i].src;
        if (s >= byte_index && (next < 0 || s < l->glyphs[next].src)) next = i;
        if (last < 0 || s > l->glyphs[last].src) last = i;
    }
    if (l->count == 0) return 0.0f;
    if (next >= 0) return l->glyphs[next].rtl ? right[next] : left[next];
    return l->glyphs[last].rtl ? left[last] : right[last];
}

int font_caret_x(const char *text, font_weight_t weight, int pixel_size, int byte_index) {
    if (!g_initialized || text == NULL || pixel_size <= 0) return 0;
    layout_t layout;
    if (!layout_build(text, weight, scaled_px(pixel_size), &layout)) return 0;
    float *edges = (float *)malloc((size_t)(layout.count + 1) * 2 * sizeof(float));
    int result = 0;
    if (edges != NULL) {
        float *left = edges, *right = edges + layout.count + 1;
        glyph_edges(&layout, left, right);
        result = (int)(layout_caret(&layout, left, right, byte_index) / g_scale + 0.5f);
        free(edges);
    }
    layout_free(&layout);
    return result;
}

int font_caret_from_x(const char *text, font_weight_t weight, int pixel_size, int x) {
    if (!g_initialized || text == NULL || pixel_size <= 0) return 0;
    int len = (int)strlen(text);
    layout_t layout;
    if (!layout_build(text, weight, scaled_px(pixel_size), &layout)) return len;
    float *edges = (float *)malloc((size_t)(layout.count + 1) * 2 * sizeof(float));
    int best = len;
    if (edges != NULL) {
        float *left = edges, *right = edges + layout.count + 1;
        float target = (float)x * g_scale, best_d = 1e30f;
        glyph_edges(&layout, left, right);
        for (int i = 0; i <= len;) {
            float d = layout_caret(&layout, left, right, i) - target;
            if (d < 0) d = -d;
            if (d < best_d) { best_d = d; best = i; }
            if (i == len) break;
            i++;
            while (i < len && ((unsigned char)text[i] & 0xC0) == 0x80) i++;
        }
        free(edges);
    }
    layout_free(&layout);
    return best;
}

int font_text_is_rtl(const char *text) {
    if (text == NULL) return 0;
    int len = (int)strlen(text);
    text_cp_t stack_cps[256];
    if (len > 256) len = 256;
    int n = text_decode_utf8(text, len, stack_cps);
    for (int i = 0; i < n; i++) {
        int c = stack_cps[i].cp;
        if ((c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF)) return 1;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return 0;
    }
    return 0;
}

void font_free_text_image(font_text_image_t *img) {
    if (img != NULL && img->pixels != NULL) {
        free(img->pixels);
        img->pixels = NULL;
        img->width = img->height = 0;
    }
}

void font_shutdown(void) {
    g_initialized = 0;
}
