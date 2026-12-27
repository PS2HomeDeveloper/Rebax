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

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#include "../../third_party/stb/image.h"

#define NANOSVG_IMPLEMENTATION
#define NANOSVG_ALL_COLOR_KEYWORDS
#include "../../third_party/nanosvg/nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "../../third_party/nanosvg/nanosvgrast.h"

#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "filesystem/rebax_fs.h"
#include "libraries/zip/zip_writer.h"
#include "tool_commands.h"
#include "tool_common.h"
#include "filesystem/path_utils.h"

static uint32_t adler32(const unsigned char *p, size_t n) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < n; i++) {
        a = (a + p[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

typedef struct {
    sb_t out;
    uint32_t bitbuf;
    int bitcnt;
} bw_t;

static void bw_bits(bw_t *w, uint32_t value, int n) {
    w->bitbuf |= value << w->bitcnt;
    w->bitcnt += n;
    while (w->bitcnt >= 8) {
        sb_putc(&w->out, (unsigned char)(w->bitbuf & 0xFF));
        w->bitbuf >>= 8;
        w->bitcnt -= 8;
    }
}

static void bw_huff(bw_t *w, uint32_t code, int n) {
    uint32_t r = 0;
    for (int i = 0; i < n; i++) {
        r = (r << 1) | (code & 1);
        code >>= 1;
    }
    bw_bits(w, r, n);
}

static const int LEN_BASE[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                  35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const int LEN_EXTRA[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                   3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const int DIST_BASE[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                                   257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
                                   8193, 12289, 16385, 24577 };
static const int DIST_EXTRA[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
                                    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

static void put_literal(bw_t *w, int lit) {
    if (lit < 144) bw_huff(w, (uint32_t)(0x30 + lit), 8);
    else bw_huff(w, (uint32_t)(0x190 + lit - 144), 9);
}

static void put_length(bw_t *w, int len) {
    int i = 28;
    while (LEN_BASE[i] > len) i--;
    int sym = 257 + i;
    if (sym < 280) bw_huff(w, (uint32_t)(sym - 256), 7);
    else bw_huff(w, (uint32_t)(0xC0 + sym - 280), 8);
    if (LEN_EXTRA[i]) bw_bits(w, (uint32_t)(len - LEN_BASE[i]), LEN_EXTRA[i]);
}

static void put_dist(bw_t *w, int dist) {
    int i = 29;
    while (DIST_BASE[i] > dist) i--;
    bw_huff(w, (uint32_t)i, 5);
    if (DIST_EXTRA[i]) bw_bits(w, (uint32_t)(dist - DIST_BASE[i]), DIST_EXTRA[i]);
}

#define HASH_BITS 15
#define HASH_SIZE (1 << HASH_BITS)
#define MAX_CHAIN 128
#define WINDOW 32768

static uint32_t hash3(const unsigned char *p) {
    uint32_t v = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
    return (v * 2654435761u) >> (32 - HASH_BITS);
}

static void deflate_fixed(const unsigned char *in, size_t n, sb_t *out) {
    bw_t w = { { 0, 0, 0 }, 0, 0 };
    int32_t *head = (int32_t *)xmalloc(sizeof(int32_t) * HASH_SIZE);
    int32_t *prev = (int32_t *)xmalloc(sizeof(int32_t) * (n ? n : 1));
    for (int i = 0; i < HASH_SIZE; i++) head[i] = -1;

    bw_bits(&w, 1, 1);
    bw_bits(&w, 1, 2);

    size_t i = 0;
    while (i < n) {
        int best_len = 0, best_dist = 0;
        size_t max_len = n - i < 258 ? n - i : 258;

        if (i + 3 <= n) {
            int32_t cand = head[hash3(in + i)];
            int chain = 0;
            while (cand >= 0 && (i - (size_t)cand) <= WINDOW && chain++ < MAX_CHAIN) {
                size_t l = 0;
                while (l < max_len && in[(size_t)cand + l] == in[i + l]) l++;
                if ((int)l > best_len) {
                    best_len = (int)l;
                    best_dist = (int)(i - (size_t)cand);
                    if (l == max_len) break;
                }
                cand = prev[cand];
            }
        }

        size_t advance;
        if (best_len >= 3) {
            put_length(&w, best_len);
            put_dist(&w, best_dist);
            advance = (size_t)best_len;
        } else {
            put_literal(&w, in[i]);
            advance = 1;
        }

        for (size_t k = 0; k < advance; k++) {
            size_t pos = i + k;
            if (pos + 3 <= n) {
                uint32_t h = hash3(in + pos);
                prev[pos] = head[h];
                head[h] = (int32_t)pos;
            }
        }
        i += advance;
    }

    bw_huff(&w, 0, 7);
    if (w.bitcnt > 0) bw_bits(&w, 0, 8 - w.bitcnt);

    sb_append(out, w.out.data, w.out.len);
    sb_free(&w.out);
    free(head);
    free(prev);
}

static void zlib_compress(const unsigned char *in, size_t n, sb_t *out) {
    sb_putc(out, 0x78);
    sb_putc(out, 0x01);
    deflate_fixed(in, n, out);
    put_be32(out, adler32(in, n));
}

static void png_chunk(sb_t *out, const char *type, const unsigned char *data, size_t len) {
    put_be32(out, (uint32_t)len);
    size_t start = out->len;
    sb_append(out, type, 4);
    if (len) sb_append(out, data, len);
    put_be32(out, zip_crc32(0, out->data + start, len + 4));
}

static void write_png_rgba(const char *path, const unsigned char *rgba, int w, int h) {
    size_t stride = (size_t)w * 4;
    unsigned char *raw = (unsigned char *)xmalloc((stride + 1) * (size_t)h);
    for (int y = 0; y < h; y++) {
        raw[(size_t)y * (stride + 1)] = 0;
        memcpy(raw + (size_t)y * (stride + 1) + 1, rgba + (size_t)y * stride, stride);
    }

    sb_t z = { 0, 0, 0 };
    zlib_compress(raw, (stride + 1) * (size_t)h, &z);
    free(raw);

    sb_t png = { 0, 0, 0 };
    static const unsigned char sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    sb_append(&png, sig, 8);

    unsigned char ihdr[13];
    ihdr[0] = (unsigned char)(w >> 24); ihdr[1] = (unsigned char)(w >> 16);
    ihdr[2] = (unsigned char)(w >> 8);  ihdr[3] = (unsigned char)w;
    ihdr[4] = (unsigned char)(h >> 24); ihdr[5] = (unsigned char)(h >> 16);
    ihdr[6] = (unsigned char)(h >> 8);  ihdr[7] = (unsigned char)h;
    ihdr[8] = 8;
    ihdr[9] = 6;
    ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    png_chunk(&png, "IHDR", ihdr, 13);
    png_chunk(&png, "IDAT", z.data, z.len);
    png_chunk(&png, "IEND", NULL, 0);

    write_file(path, png.data, png.len);
    sb_free(&z);
    sb_free(&png);
}

#define ICON_CELL 64
#define SMALL_CELL 32
#define ATLAS_COLUMNS 16
#define ATLAS_SIZE (ICON_CELL * ATLAS_COLUMNS)
#define SMALL_ATLAS_SIZE (SMALL_CELL * ATLAS_COLUMNS)
#define ICONS_PER_PAGE (ATLAS_COLUMNS * ATLAS_COLUMNS)
#define MAX_ICONS 4096

typedef struct {
    char path[1600];
    char atlas[128];
    char name[128];
    int is_svg;
} icon_source_t;

static icon_source_t *g_sources = NULL;
static int g_source_count = 0;
static char g_root[1600];

static void sanitize_name(const char *in, char *out, size_t cap) {
    size_t k = 0;
    for (size_t j = 0; in[j] && k < cap - 1; j++) {
        char c = in[j];
        if (c == '-' || c == ' ') c = '_';
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') out[k++] = c;
    }
    out[k] = '\0';
}

static void collect_icon(const char *file_path, void *user_data) {
    (void)user_data;
    const char *dot = strrchr(file_path, '.');
    if (dot == NULL) return;
    int is_svg = strcmp(dot, ".svg") == 0;
    if (!is_svg && strcmp(dot, ".png") != 0) return;
    if (g_source_count >= MAX_ICONS) die("too many icon sources");
    size_t root_length = strlen(g_root);
    const char *relative = file_path + root_length;
    while (*relative == '/' || *relative == '\\') relative++;
    const char *slash = strpbrk(relative, "/\\");
    if (slash == NULL) die("icon '%s' must be inside an atlas folder (for example icons_src/common/)", file_path);
    icon_source_t *source = &g_sources[g_source_count++];
    size_t atlas_length = (size_t)(slash - relative);
    char raw_atlas[128], raw_name[128], base[1600];
    if (atlas_length >= sizeof(raw_atlas)) atlas_length = sizeof(raw_atlas) - 1;
    memcpy(raw_atlas, relative, atlas_length);
    raw_atlas[atlas_length] = '\0';
    path_utils_basename_no_ext(file_path, raw_name, (int)sizeof(raw_name));
    (void)base;
    sanitize_name(raw_atlas, source->atlas, sizeof(source->atlas));
    sanitize_name(raw_name, source->name, sizeof(source->name));
    snprintf(source->path, sizeof(source->path), "%s", file_path);
    source->is_svg = is_svg;
}

static int compare_sources(const void *a, const void *b) {
    const icon_source_t *x = (const icon_source_t *)a, *y = (const icon_source_t *)b;
    int c = strcmp(x->atlas, y->atlas);
    if (c != 0) return c;
    c = strcmp(x->name, y->name);
    if (c != 0) return c;
    return y->is_svg - x->is_svg;
}

static unsigned char *render_icon(const icon_source_t *source) {
    unsigned char *pixels = (unsigned char *)calloc((size_t)ICON_CELL * ICON_CELL * 4, 1);
    if (pixels == NULL) die("out of memory");
    if (source->is_svg) {
        size_t length = 0;
        unsigned char *text = read_file(source->path, &length);
        if (text == NULL) die("cannot read icon '%s'", source->path);
        char *copy = (char *)malloc(length + 1);
        if (copy == NULL) die("out of memory");
        memcpy(copy, text, length);
        copy[length] = '\0';
        free(text);
        NSVGimage *image = nsvgParse(copy, "px", 96.0f);
        free(copy);
        if (image == NULL || image->width <= 0.0f || image->height <= 0.0f) die("cannot parse SVG icon '%s'", source->path);
        float scale = (float)ICON_CELL / (image->width > image->height ? image->width : image->height);
        float offset_x = ((float)ICON_CELL - image->width * scale) * 0.5f;
        float offset_y = ((float)ICON_CELL - image->height * scale) * 0.5f;
        NSVGrasterizer *rasterizer = nsvgCreateRasterizer();
        if (rasterizer == NULL) die("out of memory");
        nsvgRasterize(rasterizer, image, offset_x, offset_y, scale, pixels, ICON_CELL, ICON_CELL, ICON_CELL * 4);
        nsvgDeleteRasterizer(rasterizer);
        nsvgDelete(image);
    } else {
        int w = 0, h = 0, comp = 0;
        unsigned char *decoded = stbi_load(source->path, &w, &h, &comp, 4);
        if (decoded == NULL) die("cannot read PNG '%s': %s", source->path, stbi_failure_reason());
        if (w != ICON_CELL || h != ICON_CELL) {
            stbi_image_free(decoded);
            die("icon '%s' is %dx%d; PNG icons must be exactly %dx%d (or provide an SVG)", source->path, w, h, ICON_CELL, ICON_CELL);
        }
        memcpy(pixels, decoded, (size_t)ICON_CELL * ICON_CELL * 4);
        stbi_image_free(decoded);
    }
    return pixels;
}

static void blit_cell(unsigned char *atlas, int atlas_size, const unsigned char *cell, int cell_size, int slot) {
    int ox = (slot % ATLAS_COLUMNS) * cell_size, oy = (slot / ATLAS_COLUMNS) * cell_size;
    for (int y = 0; y < cell_size; y++)
        memcpy(atlas + ((size_t)(oy + y) * (size_t)atlas_size + (size_t)ox) * 4, cell + (size_t)y * (size_t)cell_size * 4, (size_t)cell_size * 4);
}

static void halve_cell(const unsigned char *big, unsigned char *small_cell) {
    for (int y = 0; y < SMALL_CELL; y++) {
        for (int x = 0; x < SMALL_CELL; x++) {
            float r = 0, g = 0, b = 0, a = 0;
            for (int dy = 0; dy < 2; dy++) {
                for (int dx = 0; dx < 2; dx++) {
                    const unsigned char *p = big + ((size_t)(y * 2 + dy) * ICON_CELL + (size_t)(x * 2 + dx)) * 4;
                    float pa = (float)p[3];
                    r += (float)p[0] * pa; g += (float)p[1] * pa; b += (float)p[2] * pa; a += pa;
                }
            }
            unsigned char *d = small_cell + ((size_t)y * SMALL_CELL + (size_t)x) * 4;
            if (a > 0.0f) {
                d[0] = (unsigned char)(r / a + 0.5f);
                d[1] = (unsigned char)(g / a + 0.5f);
                d[2] = (unsigned char)(b / a + 0.5f);
            } else {
                d[0] = d[1] = d[2] = 0;
            }
            d[3] = (unsigned char)(a / 4.0f + 0.5f);
        }
    }
}

static void remove_png_callback(const char *file_path, void *user_data) {
    (void)user_data;
    const char *dot = strrchr(file_path, '.');
    if (dot == NULL || strcmp(dot, ".png") != 0) return;
    if (strstr(file_path, "icons_src") != NULL) return;
    rebax_fs_remove_recursive(file_path);
}

int cmd_icon_build(int argc, char **argv) {
    if (argc < 6) die("usage: icon-build <source_dir> <atlas_dir> <names.h> <pages.h>");
    const char *source_dir = argv[2];
    const char *atlas_dir = argv[3];
    const char *names_path = argv[4];
    const char *pages_path = argv[5];

    g_sources = (icon_source_t *)calloc(MAX_ICONS, sizeof(icon_source_t));
    if (g_sources == NULL) die("out of memory");
    snprintf(g_root, sizeof(g_root), "%s", source_dir);
    rebax_fs_walk_files(source_dir, collect_icon, NULL);
    if (g_source_count == 0) die("no icon sources were found in '%s'", source_dir);
    qsort(g_sources, (size_t)g_source_count, sizeof(icon_source_t), compare_sources);

    int kept = 0;
    for (int i = 0; i < g_source_count; i++) {
        if (i + 1 < g_source_count && strcmp(g_sources[i].atlas, g_sources[i + 1].atlas) == 0 && strcmp(g_sources[i].name, g_sources[i + 1].name) == 0) {
            if (g_sources[i].is_svg != g_sources[i + 1].is_svg) continue;
            die("icon '%s' exists twice in atlas '%s'", g_sources[i].name, g_sources[i].atlas);
        }
        g_sources[kept++] = g_sources[i];
    }
    g_source_count = kept;
    for (int i = 0; i < g_source_count; i++) {
        if (g_sources[i].name[0] == '\0') die("icon file '%s' has an invalid name", g_sources[i].path);
        for (int j = i + 1; j < g_source_count; j++)
            if (strcmp(g_sources[i].name, g_sources[j].name) == 0)
                die("icon name '%s' is used in more than one place ('%s' and '%s')", g_sources[i].name, g_sources[i].path, g_sources[j].path);
    }

    if (!rebax_fs_mkdir_p(atlas_dir)) die("cannot create icon atlas directory '%s'", atlas_dir);
    rebax_fs_walk_files(atlas_dir, remove_png_callback, NULL);

    sb_t names = { 0, 0, 0 }, pages_body = { 0, 0, 0 }, page_names = { 0, 0, 0 }, icon_pages = { 0, 0, 0 }, icon_slots = { 0, 0, 0 };
    sb_puts(&names, "/* Generated by rebax-tool icon-build from resources/images/icons/icons_src/ - do not edit. */\n");
    sb_puts(&names, "#ifndef ICON_NAMES_H\n#define ICON_NAMES_H\n");

    int page_total = 0;
    int index = 0;
    while (index < g_source_count) {
        int end = index;
        while (end < g_source_count && strcmp(g_sources[end].atlas, g_sources[index].atlas) == 0) end++;
        for (int first = index; first < end; first += ICONS_PER_PAGE) {
            int last = first + ICONS_PER_PAGE < end ? first + ICONS_PER_PAGE : end;
            int page_number = (first - index) / ICONS_PER_PAGE + 1;
            char page_name[200], large_path[1700], small_path[1700];
            if (page_number == 1) snprintf(page_name, sizeof(page_name), "%s", g_sources[index].atlas);
            else snprintf(page_name, sizeof(page_name), "%s_%d", g_sources[index].atlas, page_number);
            unsigned char *large = (unsigned char *)calloc((size_t)ATLAS_SIZE * ATLAS_SIZE * 4, 1);
            unsigned char *small_atlas = (unsigned char *)calloc((size_t)SMALL_ATLAS_SIZE * SMALL_ATLAS_SIZE * 4, 1);
            unsigned char small_cell[SMALL_CELL * SMALL_CELL * 4];
            if (large == NULL || small_atlas == NULL) die("out of memory");
            for (int i = first; i < last; i++) {
                int slot = i - first;
                unsigned char *cell = render_icon(&g_sources[i]);
                blit_cell(large, ATLAS_SIZE, cell, ICON_CELL, slot);
                halve_cell(cell, small_cell);
                blit_cell(small_atlas, SMALL_ATLAS_SIZE, small_cell, SMALL_CELL, slot);
                free(cell);
                sb_printf(&icon_pages, "%d,", page_total);
                sb_printf(&icon_slots, "%d,", slot);
            }
            snprintf(large_path, sizeof(large_path), "%s/%s.png", atlas_dir, page_name);
            snprintf(small_path, sizeof(small_path), "%s/%s_small.png", atlas_dir, page_name);
            write_png_rgba(large_path, large, ATLAS_SIZE, ATLAS_SIZE);
            write_png_rgba(small_path, small_atlas, SMALL_ATLAS_SIZE, SMALL_ATLAS_SIZE);
            free(large);
            free(small_atlas);
            sb_printf(&page_names, "    \"%s\",\n", page_name);
            page_total++;
        }
        index = end;
    }

    for (int i = 0; i < g_source_count; i++) sb_printf(&names, "#define ICON_%s %d\n", g_sources[i].name, i);
    sb_printf(&names, "#define ICON_COUNT %d\n#endif\n", g_source_count);
    write_file(names_path, names.data, names.len);

    sb_puts(&pages_body, "/* Generated by rebax-tool icon-build; do not edit. */\n");
    sb_puts(&pages_body, "#ifndef ICON_ATLAS_PAGES_H\n#define ICON_ATLAS_PAGES_H\n\n");
    sb_printf(&pages_body, "#define ICON_ATLAS_PAGE_COUNT %d\n#define ICON_ATLAS_ICON_COUNT %d\n\n", page_total, g_source_count);
    sb_puts(&pages_body, "static const char *const ICON_ATLAS_PAGE_NAMES[ICON_ATLAS_PAGE_COUNT] = {\n");
    sb_append(&pages_body, page_names.data, page_names.len);
    sb_puts(&pages_body, "};\n\nstatic const unsigned char ICON_ATLAS_ICON_PAGE[ICON_ATLAS_ICON_COUNT] = { ");
    sb_append(&pages_body, icon_pages.data, icon_pages.len);
    sb_puts(&pages_body, " };\n\nstatic const unsigned char ICON_ATLAS_ICON_SLOT[ICON_ATLAS_ICON_COUNT] = { ");
    sb_append(&pages_body, icon_slots.data, icon_slots.len);
    sb_puts(&pages_body, " };\n\n#endif\n");
    write_file(pages_path, pages_body.data, pages_body.len);

    sb_free(&names); sb_free(&pages_body); sb_free(&page_names); sb_free(&icon_pages); sb_free(&icon_slots);
    free(g_sources);
    g_sources = NULL;
    return 0;
}
