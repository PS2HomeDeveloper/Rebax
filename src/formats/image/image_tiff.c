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

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "formats/image/image_tiff.h"
#include "stb/image.h"

unsigned char *stbi_zlib_compress(unsigned char *data, int data_len, int *out_len, int quality);

#define TAG_WIDTH 256
#define TAG_HEIGHT 257
#define TAG_BITS 258
#define TAG_COMPRESSION 259
#define TAG_PHOTOMETRIC 262
#define TAG_FILL_ORDER 266
#define TAG_STRIP_OFFSETS 273
#define TAG_SAMPLES 277
#define TAG_ROWS_PER_STRIP 278
#define TAG_STRIP_COUNTS 279
#define TAG_PLANAR 284
#define TAG_PREDICTOR 317
#define TAG_COLOR_MAP 320
#define TAG_TILE_WIDTH 322
#define TAG_TILE_LENGTH 323
#define TAG_TILE_OFFSETS 324
#define TAG_TILE_COUNTS 325
#define TAG_EXTRA_SAMPLES 338
#define TAG_SAMPLE_FORMAT 339

typedef struct {
    const unsigned char *data;
    size_t size;
    int little;
} reader_t;

typedef struct {
    uint32_t width, height, bits, compression, photometric, samples, rows_per_strip, planar, predictor;
    uint32_t tile_width, tile_length, extra, sample_format, fill_order;
    uint32_t *offsets, *counts, unit_count;
    uint16_t *color_map;
    uint32_t color_map_count;
} image_t;

static uint32_t rd16(const reader_t *r, size_t at) {
    if (at + 2 > r->size) return 0;
    return r->little ? (uint32_t)(r->data[at] | (r->data[at + 1] << 8)) : (uint32_t)((r->data[at] << 8) | r->data[at + 1]);
}

static uint32_t rd32(const reader_t *r, size_t at) {
    if (at + 4 > r->size) return 0;
    if (r->little) return (uint32_t)r->data[at] | ((uint32_t)r->data[at + 1] << 8) | ((uint32_t)r->data[at + 2] << 16) | ((uint32_t)r->data[at + 3] << 24);
    return ((uint32_t)r->data[at] << 24) | ((uint32_t)r->data[at + 1] << 16) | ((uint32_t)r->data[at + 2] << 8) | (uint32_t)r->data[at + 3];
}

static uint32_t *entry_values(const reader_t *r, size_t entry, uint32_t *count) {
    uint32_t type = rd16(r, entry + 2), n = rd32(r, entry + 4), size, i;
    size_t at;
    uint32_t *values;
    size = type == 3 ? 2u : (type == 4 ? 4u : (type == 1 || type == 6 || type == 7 ? 1u : 0u));
    *count = 0;
    if (size == 0 || n == 0 || n > 0x1000000u) return NULL;
    at = (size_t)n * size <= 4 ? entry + 8 : (size_t)rd32(r, entry + 8);
    if (at + (size_t)n * size > r->size) return NULL;
    values = (uint32_t *)malloc(sizeof(uint32_t) * n);
    if (values == NULL) return NULL;
    for (i = 0; i < n; i++) values[i] = size == 2 ? rd16(r, at + i * 2) : (size == 4 ? rd32(r, at + (size_t)i * 4) : r->data[at + i]);
    *count = n;
    return values;
}

static uint32_t entry_first(const reader_t *r, size_t entry, uint32_t fallback) {
    uint32_t count;
    uint32_t *values = entry_values(r, entry, &count);
    uint32_t value = values != NULL ? values[0] : fallback;
    free(values);
    return value;
}

static void image_free(image_t *img) {
    free(img->offsets);
    free(img->counts);
    free(img->color_map);
}

static int parse(const reader_t *r, image_t *img) {
    uint32_t ifd, entries, i;
    memset(img, 0, sizeof(*img));
    img->bits = 1; img->compression = 1; img->samples = 1; img->planar = 1; img->predictor = 1; img->fill_order = 1; img->sample_format = 1;
    if (r->size < 8) return 0;
    ifd = rd32(r, 4);
    if (ifd + 2 > r->size) return 0;
    entries = rd16(r, ifd);
    if (ifd + 2 + (size_t)entries * 12 > r->size) return 0;
    for (i = 0; i < entries; i++) {
        size_t e = ifd + 2 + (size_t)i * 12;
        uint32_t tag = rd16(r, e), count;
        switch (tag) {
            case TAG_WIDTH: img->width = entry_first(r, e, 0); break;
            case TAG_HEIGHT: img->height = entry_first(r, e, 0); break;
            case TAG_BITS: img->bits = entry_first(r, e, 1); break;
            case TAG_COMPRESSION: img->compression = entry_first(r, e, 1); break;
            case TAG_PHOTOMETRIC: img->photometric = entry_first(r, e, 1); break;
            case TAG_FILL_ORDER: img->fill_order = entry_first(r, e, 1); break;
            case TAG_SAMPLES: img->samples = entry_first(r, e, 1); break;
            case TAG_ROWS_PER_STRIP: img->rows_per_strip = entry_first(r, e, 0); break;
            case TAG_PLANAR: img->planar = entry_first(r, e, 1); break;
            case TAG_PREDICTOR: img->predictor = entry_first(r, e, 1); break;
            case TAG_TILE_WIDTH: img->tile_width = entry_first(r, e, 0); break;
            case TAG_TILE_LENGTH: img->tile_length = entry_first(r, e, 0); break;
            case TAG_EXTRA_SAMPLES: img->extra = entry_first(r, e, 0); break;
            case TAG_SAMPLE_FORMAT: img->sample_format = entry_first(r, e, 1); break;
            case TAG_STRIP_OFFSETS: case TAG_TILE_OFFSETS: free(img->offsets); img->offsets = entry_values(r, e, &img->unit_count); break;
            case TAG_STRIP_COUNTS: case TAG_TILE_COUNTS: free(img->counts); img->counts = entry_values(r, e, &count); break;
            case TAG_COLOR_MAP: {
                uint32_t *values = entry_values(r, e, &count);
                uint32_t k;
                if (values != NULL) {
                    img->color_map = (uint16_t *)malloc(sizeof(uint16_t) * count);
                    if (img->color_map != NULL) {
                        for (k = 0; k < count; k++) img->color_map[k] = (uint16_t)values[k];
                        img->color_map_count = count;
                    }
                    free(values);
                }
                break;
            }
            default: break;
        }
    }
    if (img->width == 0 || img->height == 0 || img->width > 65535 || img->height > 65535) return 0;
    if (img->offsets == NULL || img->counts == NULL) return 0;
    if (img->rows_per_strip == 0 || img->rows_per_strip > img->height) img->rows_per_strip = img->height;
    return 1;
}

static size_t lzw_decode(const unsigned char *src, size_t size, unsigned char *dst, size_t capacity) {
    uint16_t prefix[4096];
    unsigned char suffix[4096], stack[4097];
    uint32_t buffer = 0;
    int bits = 0, width = 9, next = 258, previous = -1;
    size_t at = 0, out = 0;
    while (1) {
        int code, current, depth = 0;
        while (bits < width && at < size) {
            buffer = (buffer << 8) | src[at++];
            bits += 8;
        }
        if (bits < width) break;
        code = (int)((buffer >> (bits - width)) & ((1u << width) - 1));
        bits -= width;
        if (code == 257) break;
        if (code == 256) {
            width = 9;
            next = 258;
            previous = -1;
            continue;
        }
        if (previous < 0) {
            if (code > 255 || out >= capacity) break;
            dst[out++] = (unsigned char)code;
            previous = code;
            continue;
        }
        current = code;
        if (code >= next) {
            if (code > next) break;
            current = previous;
        }
        while (current >= 258 && depth < 4096) {
            stack[depth++] = suffix[current];
            current = prefix[current];
        }
        stack[depth++] = (unsigned char)current;
        {
            unsigned char first = stack[depth - 1];
            if (code >= next) {
                if (out < capacity) dst[out] = 0;
            }
            while (depth > 0 && out < capacity) dst[out++] = stack[--depth];
            if (code >= next && out < capacity) dst[out++] = first;
            if (next < 4096) {
                prefix[next] = (uint16_t)previous;
                suffix[next] = first;
                next++;
            }
        }
        if (next >= (1 << width) - 1 && width < 12) width++;
        previous = code;
        if (out >= capacity) break;
    }
    return out;
}

static size_t packbits_decode(const unsigned char *src, size_t size, unsigned char *dst, size_t capacity) {
    size_t at = 0, out = 0;
    while (at < size && out < capacity) {
        int n = (signed char)src[at++];
        if (n >= 0) {
            size_t count = (size_t)n + 1;
            if (at + count > size) count = size - at;
            if (out + count > capacity) count = capacity - out;
            memcpy(dst + out, src + at, count);
            at += (size_t)n + 1;
            out += count;
        } else if (n != -128) {
            size_t count = (size_t)(1 - n);
            if (at >= size) break;
            if (out + count > capacity) count = capacity - out;
            memset(dst + out, src[at++], count);
            out += count;
        }
    }
    return out;
}

static int unit_decode(const reader_t *r, const image_t *img, uint32_t index, unsigned char *dst, size_t capacity) {
    size_t offset = img->offsets[index], count = img->counts[index], got = 0;
    if (offset > r->size || count > r->size - offset) return 0;
    memset(dst, 0, capacity);
    if (img->compression == 1) {
        got = count < capacity ? count : capacity;
        memcpy(dst, r->data + offset, got);
    } else if (img->compression == 5) {
        got = lzw_decode(r->data + offset, count, dst, capacity);
    } else if (img->compression == 32773) {
        got = packbits_decode(r->data + offset, count, dst, capacity);
    } else if (img->compression == 8 || img->compression == 32946) {
        int length = 0;
        char *plain = stbi_zlib_decode_malloc((const char *)(r->data + offset), (int)count, &length);
        if (plain == NULL) return 0;
        got = (size_t)length < capacity ? (size_t)length : capacity;
        memcpy(dst, plain, got);
        free(plain);
    } else {
        return 0;
    }
    return got > 0;
}

static void undo_predictor(const reader_t *r, const image_t *img, unsigned char *row_data, int rows, int width) {
    int y, x, c, spp = (int)img->samples;
    size_t row_bytes = ((size_t)width * spp * img->bits + 7) / 8;
    if (img->predictor != 2) return;
    for (y = 0; y < rows; y++) {
        unsigned char *row = row_data + (size_t)y * row_bytes;
        if (img->bits == 8) {
            for (x = spp; x < width * spp; x++) row[x] = (unsigned char)(row[x] + row[x - spp]);
        } else if (img->bits == 16) {
            for (x = spp; x < width * spp; x++) {
                unsigned a = r->little ? (unsigned)(row[x * 2] | (row[x * 2 + 1] << 8)) : (unsigned)((row[x * 2] << 8) | row[x * 2 + 1]);
                unsigned b = r->little ? (unsigned)(row[(x - spp) * 2] | (row[(x - spp) * 2 + 1] << 8)) : (unsigned)((row[(x - spp) * 2] << 8) | row[(x - spp) * 2 + 1]);
                unsigned v = (a + b) & 0xFFFFu;
                if (r->little) { row[x * 2] = (unsigned char)(v & 255); row[x * 2 + 1] = (unsigned char)(v >> 8); }
                else { row[x * 2] = (unsigned char)(v >> 8); row[x * 2 + 1] = (unsigned char)(v & 255); }
            }
        }
        (void)c;
    }
}

static unsigned sample_value(const reader_t *r, const image_t *img, const unsigned char *row, uint32_t index, unsigned *raw) {
    uint32_t bits = img->bits;
    unsigned value;
    if (bits == 8) {
        value = row[index];
        *raw = value;
        return value;
    }
    if (bits == 16) {
        value = r->little ? (unsigned)(row[index * 2] | (row[index * 2 + 1] << 8)) : (unsigned)((row[index * 2] << 8) | row[index * 2 + 1]);
        *raw = value;
        return value >> 8;
    }
    {
        uint32_t bit = index * bits;
        unsigned byte = row[bit / 8];
        unsigned shift = img->fill_order == 2 ? (bit % 8) : 8 - bits - (bit % 8);
        value = (byte >> shift) & ((1u << bits) - 1);
        *raw = value;
        return value * 255u / ((1u << bits) - 1);
    }
}

static void convert_row(const reader_t *r, const image_t *img, const unsigned char *row, int width, unsigned char *out) {
    int x, spp = (int)img->samples;
    int has_alpha = img->photometric == 2 ? (spp >= 4) : (img->photometric == 5 ? 0 : (spp >= 2 && img->photometric != 3));
    for (x = 0; x < width; x++) {
        unsigned raw, s[5] = { 0, 0, 0, 0, 0 };
        int k;
        unsigned char *d = out + (size_t)x * 4;
        for (k = 0; k < spp && k < 5; k++) s[k] = sample_value(r, img, row, (uint32_t)(x * spp + k), &raw);
        if (img->photometric == 3) {
            unsigned index;
            uint32_t entries = 1u << img->bits;
            sample_value(r, img, row, (uint32_t)(x * spp), &index);
            if (img->color_map == NULL || index >= entries || img->color_map_count < entries * 3) { d[0] = d[1] = d[2] = (unsigned char)index; d[3] = 255; continue; }
            d[0] = (unsigned char)(img->color_map[index] >> 8);
            d[1] = (unsigned char)(img->color_map[entries + index] >> 8);
            d[2] = (unsigned char)(img->color_map[entries * 2 + index] >> 8);
            d[3] = 255;
        } else if (img->photometric == 2) {
            d[0] = (unsigned char)s[0]; d[1] = (unsigned char)s[1]; d[2] = (unsigned char)s[2];
            d[3] = has_alpha ? (unsigned char)s[3] : 255;
        } else if (img->photometric == 5) {
            unsigned c = s[0], m = s[1], y = s[2], kk = spp >= 4 ? s[3] : 0;
            d[0] = (unsigned char)((255 - c) * (255 - kk) / 255);
            d[1] = (unsigned char)((255 - m) * (255 - kk) / 255);
            d[2] = (unsigned char)((255 - y) * (255 - kk) / 255);
            d[3] = 255;
        } else {
            unsigned g = img->photometric == 0 ? 255 - s[0] : s[0];
            d[0] = d[1] = d[2] = (unsigned char)g;
            d[3] = has_alpha ? (unsigned char)s[1] : 255;
        }
        if (has_alpha && img->extra == 1 && d[3] > 0 && d[3] < 255)
            for (k = 0; k < 3; k++) {
                unsigned v = d[k] * 255u / d[3];
                d[k] = (unsigned char)(v > 255 ? 255 : v);
            }
    }
}

unsigned char *image_tiff_decode(const unsigned char *data, size_t size, int *width, int *height) {
    reader_t r;
    image_t img;
    unsigned char *rgba = NULL, *unit = NULL;
    uint32_t w, h, tile_w, tile_h, across, down, u;
    size_t unit_capacity;
    int ok = 0;
    if (data == NULL || size < 8) return NULL;
    r.data = data;
    r.size = size;
    if (data[0] == 'I' && data[1] == 'I') r.little = 1;
    else if (data[0] == 'M' && data[1] == 'M') r.little = 0;
    else return NULL;
    if (rd16(&r, 2) != 42) return NULL;
    if (!parse(&r, &img)) { image_free(&img); return NULL; }
    if (img.planar != 1 || img.sample_format > 2 || (img.bits != 1 && img.bits != 2 && img.bits != 4 && img.bits != 8 && img.bits != 16) ||
        img.samples == 0 || img.samples > 8 || (img.photometric != 0 && img.photometric != 1 && img.photometric != 2 && img.photometric != 3 && img.photometric != 5) ||
        (img.compression != 1 && img.compression != 5 && img.compression != 8 && img.compression != 32946 && img.compression != 32773) ||
        (img.photometric == 2 && img.samples < 3) || (img.photometric == 5 && img.samples < 4)) {
        image_free(&img);
        return NULL;
    }
    w = img.width; h = img.height;
    if ((size_t)w * h > 0x4000000u) { image_free(&img); return NULL; }
    rgba = (unsigned char *)calloc((size_t)w * h, 4);
    if (rgba == NULL) { image_free(&img); return NULL; }
    if (img.tile_width > 0 && img.tile_length > 0) { tile_w = img.tile_width; tile_h = img.tile_length; }
    else { tile_w = w; tile_h = img.rows_per_strip; }
    across = (w + tile_w - 1) / tile_w;
    down = (h + tile_h - 1) / tile_h;
    if ((size_t)across * down > img.unit_count || (size_t)across * down > img.unit_count) goto done;
    unit_capacity = (((size_t)tile_w * img.samples * img.bits + 7) / 8) * tile_h;
    if (unit_capacity == 0 || unit_capacity > 0x8000000u) goto done;
    unit = (unsigned char *)malloc(unit_capacity);
    if (unit == NULL) goto done;
    for (u = 0; u < across * down; u++) {
        uint32_t tx = (u % across) * tile_w, ty = (u / across) * tile_h, rows, y;
        size_t row_bytes = ((size_t)tile_w * img.samples * img.bits + 7) / 8;
        rows = tile_h;
        if (ty + rows > h && !(img.tile_width > 0)) rows = h - ty;
        if (!unit_decode(&r, &img, u, unit, row_bytes * tile_h)) continue;
        undo_predictor(&r, &img, unit, (int)tile_h, (int)tile_w);
        for (y = 0; y < rows && ty + y < h; y++) {
            int cols = (int)(tx + tile_w <= w ? tile_w : w - tx);
            convert_row(&r, &img, unit + (size_t)y * row_bytes, cols, rgba + ((size_t)(ty + y) * w + tx) * 4);
        }
    }
    ok = 1;
done:
    free(unit);
    image_free(&img);
    if (!ok) { free(rgba); return NULL; }
    *width = (int)w;
    *height = (int)h;
    return rgba;
}

static void put16(unsigned char *p, unsigned v) { p[0] = (unsigned char)(v & 255); p[1] = (unsigned char)(v >> 8); }
static void put32(unsigned char *p, uint32_t v) { p[0] = (unsigned char)(v & 255); p[1] = (unsigned char)((v >> 8) & 255); p[2] = (unsigned char)((v >> 16) & 255); p[3] = (unsigned char)(v >> 24); }

static void put_entry(unsigned char *p, unsigned tag, unsigned type, uint32_t count, uint32_t value) {
    put16(p, tag);
    put16(p + 2, type);
    put32(p + 4, count);
    if (type == 3 && count == 1) { put16(p + 8, value); put16(p + 10, 0); }
    else put32(p + 8, value);
}

int image_tiff_encode(const unsigned char *rgba, int width, int height, int compress, unsigned char **out, size_t *out_size) {
    size_t count = (size_t)width * (size_t)height, i;
    int alpha = 0, samples, entries, stored = 0, compression = 1;
    unsigned char *raw, *payload, *file;
    size_t raw_size, payload_size, ifd_size, bits_at, data_at, total;
    if (rgba == NULL || width <= 0 || height <= 0 || out == NULL || out_size == NULL) return 0;
    for (i = 0; i < count; i++)
        if (rgba[i * 4 + 3] != 255) { alpha = 1; break; }
    samples = alpha ? 4 : 3;
    raw_size = count * (size_t)samples;
    if (raw_size > 0x7FFFFF00u) return 0;
    raw = (unsigned char *)malloc(raw_size);
    if (raw == NULL) return 0;
    for (i = 0; i < count; i++) memcpy(raw + i * (size_t)samples, rgba + i * 4, (size_t)samples);
    payload = raw;
    payload_size = raw_size;
    if (compress) {
        int length = 0;
        unsigned char *packed = stbi_zlib_compress(raw, (int)raw_size, &length, 8);
        if (packed != NULL && length > 0 && (size_t)length < raw_size) {
            payload = packed;
            payload_size = (size_t)length;
            compression = 8;
            stored = 1;
        } else {
            free(packed);
        }
    }
    entries = alpha ? 12 : 11;
    ifd_size = 2 + (size_t)entries * 12 + 4;
    bits_at = 8 + ifd_size;
    data_at = bits_at + (size_t)samples * 2;
    total = data_at + payload_size;
    file = (unsigned char *)calloc(total, 1);
    if (file == NULL) {
        if (stored) free(payload);
        free(raw);
        return 0;
    }
    file[0] = 'I'; file[1] = 'I'; put16(file + 2, 42); put32(file + 4, 8);
    put16(file + 8, (unsigned)entries);
    {
        unsigned char *e = file + 10;
        put_entry(e, TAG_WIDTH, 4, 1, (uint32_t)width); e += 12;
        put_entry(e, TAG_HEIGHT, 4, 1, (uint32_t)height); e += 12;
        put_entry(e, TAG_BITS, 3, (uint32_t)samples, (uint32_t)bits_at); e += 12;
        put_entry(e, TAG_COMPRESSION, 3, 1, (uint32_t)compression); e += 12;
        put_entry(e, TAG_PHOTOMETRIC, 3, 1, 2); e += 12;
        put_entry(e, TAG_STRIP_OFFSETS, 4, 1, (uint32_t)data_at); e += 12;
        put_entry(e, TAG_SAMPLES, 3, 1, (uint32_t)samples); e += 12;
        put_entry(e, TAG_ROWS_PER_STRIP, 4, 1, (uint32_t)height); e += 12;
        put_entry(e, TAG_STRIP_COUNTS, 4, 1, (uint32_t)payload_size); e += 12;
        put_entry(e, TAG_PLANAR, 3, 1, 1); e += 12;
        put_entry(e, TAG_PREDICTOR, 3, 1, 1); e += 12;
        if (alpha) put_entry(e, TAG_EXTRA_SAMPLES, 3, 1, 2);
    }
    for (i = 0; i < (size_t)samples; i++) put16(file + bits_at + i * 2, 8);
    memcpy(file + data_at, payload, payload_size);
    if (stored) free(payload);
    free(raw);
    *out = file;
    *out_size = total;
    return 1;
}
