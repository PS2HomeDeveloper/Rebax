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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <strings.h>

#include "filesystem/path_utils.h"
#include "formats/image/image_tiff.h"
#include "formats/image/image_webp.h"
#include "formats/image_loader.h"
#include "formats/tim/tim_codec.h"
#include "image_decode.h"

#define PSM_32   0x00
#define PSM_24   0x01
#define PSM_16   0x02
#define PSM_16S  0x0A
#define PSM_T8   0x13
#define PSM_T4   0x14

static unsigned short read_u16le(const unsigned char *p) {
    return (unsigned short)(p[0] | (p[1] << 8));
}

static void unpack_5551(unsigned short val, unsigned char *out_rgba) {
    unsigned int r5 = val & 0x1F;
    unsigned int g5 = (val >> 5) & 0x1F;
    unsigned int b5 = (val >> 10) & 0x1F;
    unsigned int a1 = (val >> 15) & 0x1;

    out_rgba[0] = (unsigned char)((r5 << 3) | (r5 >> 2));
    out_rgba[1] = (unsigned char)((g5 << 3) | (g5 >> 2));
    out_rgba[2] = (unsigned char)((b5 << 3) | (b5 >> 2));
    out_rgba[3] = a1 ? 255 : 0;
}

static unsigned char *read_whole_file(const char *path, long *out_size) {
    FILE *file = fopen(path, "rb");
    if (file == NULL) return NULL;
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    if (size <= 0 || size > 0x7fffffff) { fclose(file); return NULL; }
    unsigned char *bytes = (unsigned char *)malloc((size_t)size);
    if (bytes == NULL) { fclose(file); return NULL; }
    size_t got = fread(bytes, 1, (size_t)size, file);
    fclose(file);
    if (got != (size_t)size) { free(bytes); return NULL; }
    *out_size = size;
    return bytes;
}

unsigned char *image_loader_decode_memory(const unsigned char *bytes, size_t size, int *out_width, int *out_height) {
    int w = 0, h = 0;
    unsigned char *pixels;
    if (bytes == NULL || size < 12 || size > 0x7fffffff) return NULL;
    if ((bytes[0] == 'I' && bytes[1] == 'I' && bytes[2] == 42 && bytes[3] == 0) || (bytes[0] == 'M' && bytes[1] == 'M' && bytes[2] == 0 && bytes[3] == 42))
        pixels = image_tiff_decode(bytes, size, &w, &h);
    else if (memcmp(bytes, "RIFF", 4) == 0 && memcmp(bytes + 8, "WEBP", 4) == 0) pixels = image_webp_decode(bytes, size, &w, &h);
    else pixels = rebax_image_decode(bytes, (int)size, &w, &h);
    if (pixels == NULL) return NULL;
    *out_width = w;
    *out_height = h;
    return pixels;
}

static unsigned char *load_generic(const char *path, int *out_width, int *out_height) {
    long size = 0;
    unsigned char *bytes = read_whole_file(path, &size);
    unsigned char *pixels;
    if (bytes == NULL) return NULL;
    pixels = image_loader_decode_memory(bytes, (size_t)size, out_width, out_height);
    free(bytes);
    return pixels;
}

static unsigned char *load_raw(const char *path, int width, int height, int psm) {
    if (width <= 0 || height <= 0) return NULL;

    FILE *f = fopen(path, "rb");
    if (f == NULL) return NULL;

    size_t pixel_count = (size_t)width * (size_t)height;
    unsigned char *out = malloc(pixel_count * 4);
    if (out == NULL) { fclose(f); return NULL; }

    int ok = 1;
    if (psm == PSM_32) {
        unsigned char *raw = malloc(pixel_count * 4);
        if (raw == NULL || fread(raw, 1, pixel_count * 4, f) != pixel_count * 4) ok = 0;
        else memcpy(out, raw, pixel_count * 4);
        free(raw);
    } else if (psm == PSM_24) {
        unsigned char *raw = malloc(pixel_count * 3);
        if (raw == NULL || fread(raw, 1, pixel_count * 3, f) != pixel_count * 3) ok = 0;
        else {
            for (size_t i = 0; i < pixel_count; i++) {
                out[i * 4 + 0] = raw[i * 3 + 0];
                out[i * 4 + 1] = raw[i * 3 + 1];
                out[i * 4 + 2] = raw[i * 3 + 2];
                out[i * 4 + 3] = 255;
            }
        }
        free(raw);
    } else if (psm == PSM_16 || psm == PSM_16S) {
        unsigned char *raw = malloc(pixel_count * 2);
        if (raw == NULL || fread(raw, 1, pixel_count * 2, f) != pixel_count * 2) ok = 0;
        else {
            for (size_t i = 0; i < pixel_count; i++) {
                unsigned short val = read_u16le(raw + i * 2);
                unpack_5551(val, out + i * 4);
            }
        }
        free(raw);
    } else {
        ok = 0;
    }

    fclose(f);
    if (!ok) { free(out); return NULL; }
    return out;
}

unsigned char *image_loader_editor_load(const char *path, int *out_width, int *out_height,
                                         int raw_width, int raw_height, int raw_psm) {
    if (path_utils_has_suffix_ci(path, ".png") || path_utils_has_suffix_ci(path, ".jpg") || path_utils_has_suffix_ci(path, ".jpeg") ||
        path_utils_has_suffix_ci(path, ".bmp") || path_utils_has_suffix_ci(path, ".tga") ||
        path_utils_has_suffix_ci(path, ".gif") || path_utils_has_suffix_ci(path, ".psd") || path_utils_has_suffix_ci(path, ".hdr") ||
        path_utils_has_suffix_ci(path, ".tif") || path_utils_has_suffix_ci(path, ".tiff") || path_utils_has_suffix_ci(path, ".webp")) {
        return load_generic(path, out_width, out_height);
    } else if (path_utils_has_suffix_ci(path, ".raw")) {
        unsigned char *result = load_raw(path, raw_width, raw_height, raw_psm);
        if (result != NULL) { *out_width = raw_width; *out_height = raw_height; }
        return result;
    } else if (path_utils_has_suffix_ci(path, ".tm2") || path_utils_has_suffix_ci(path, ".tim2") || path_utils_has_suffix_ci(path, ".tim")) {
        rebax_decoded_image_t decoded;
        if (rebax_tim_decode_file(path, &decoded)) {
            *out_width = decoded.width;
            *out_height = decoded.height;
            return decoded.rgba;
        }
        return NULL;
    }

    return NULL;
}
