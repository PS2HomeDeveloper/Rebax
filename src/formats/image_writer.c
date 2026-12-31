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

#define STB_IMAGE_WRITE_IMPLEMENTATION
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb/image_write.h"

#include "formats/image/image_gif.h"
#include "formats/image/image_psd.h"
#include "formats/image/image_tiff.h"
#include "formats/image/image_webp.h"
#include "formats/image_writer.h"
#include "formats/tim/tim_codec.h"

static const char *extension_of(const char *path) {
    const char *dot = strrchr(path, '.');
    return dot != NULL ? dot + 1 : "";
}

static int is_tim1(const char *ext) { return strcasecmp(ext, "tim") == 0; }
static int is_tim2(const char *ext) { return strcasecmp(ext, "tm2") == 0 || strcasecmp(ext, "tim2") == 0; }

int image_writer_can_write(const char *path) {
    const char *ext = extension_of(path);
    return strcasecmp(ext, "png") == 0 || strcasecmp(ext, "bmp") == 0 || strcasecmp(ext, "tga") == 0 || is_tim1(ext) || is_tim2(ext);
}

int image_writer_can_convert_to(const char *path) {
    const char *ext = extension_of(path);
    return image_writer_can_write(path) || strcasecmp(ext, "jpg") == 0 || strcasecmp(ext, "jpeg") == 0 || strcasecmp(ext, "tif") == 0 ||
           strcasecmp(ext, "tiff") == 0 || strcasecmp(ext, "webp") == 0 || strcasecmp(ext, "gif") == 0 || strcasecmp(ext, "psd") == 0 ||
           strcasecmp(ext, "hdr") == 0;
}

int image_writer_is_indexed_format(const char *path) {
    const char *ext = extension_of(path);
    return is_tim1(ext) || is_tim2(ext);
}

static int file_head(const char *path, unsigned char *out, size_t size) {
    FILE *f = fopen(path, "rb");
    if (f == NULL) return 0;
    size_t got = fread(out, 1, size, f);
    fclose(f);
    return got == size;
}

int image_writer_detect_bits(const char *path) {
    unsigned char head[8];
    const char *ext = extension_of(path);
    if (is_tim2(ext) || (is_tim1(ext) && file_head(path, head, 4) && memcmp(head, "TIM2", 4) == 0)) {
        switch (rebax_tim2_format_from_file(path)) {
            case REBAX_TIM2_4BIT: case REBAX_TIM2_4HL: case REBAX_TIM2_4HH: return 4;
            case REBAX_TIM2_8BIT: case REBAX_TIM2_8H: return 8;
            case REBAX_TIM2_16BIT: case REBAX_TIM2_16S: return 16;
            case REBAX_TIM2_24BIT: return 24;
            default: return 32;
        }
    }
    if (is_tim1(ext) && file_head(path, head, 8)) {
        static const int bits[4] = {4, 8, 16, 24};
        return bits[head[4] & 3];
    }
    return 32;
}

static unsigned char *flatten_on_white(const unsigned char *rgba, int width, int height) {
    size_t count = (size_t)width * (size_t)height;
    unsigned char *rgb = (unsigned char *)malloc(count * 3);
    if (rgb == NULL) return NULL;
    for (size_t i = 0; i < count; i++) {
        unsigned a = rgba[i * 4 + 3];
        for (size_t c = 0; c < 3; c++) rgb[i * 3 + c] = (unsigned char)((rgba[i * 4 + c] * a + 255u * (255u - a) + 127u) / 255u);
    }
    return rgb;
}

static int write_buffer(const char *path, const unsigned char *data, size_t size) {
    FILE *f = fopen(path, "wb");
    int ok;
    if (f == NULL) return 0;
    ok = fwrite(data, 1, size, f) == size;
    return fclose(f) == 0 && ok;
}

static int write_encoded(const char *path, int (*encode)(const unsigned char *, int, int, unsigned char **, size_t *), const unsigned char *rgba, int width, int height) {
    unsigned char *data = NULL;
    size_t size = 0;
    int ok;
    if (!encode(rgba, width, height, &data, &size)) return 0;
    ok = write_buffer(path, data, size);
    free(data);
    return ok;
}

static int encode_tiff_plain(const unsigned char *rgba, int width, int height, unsigned char **out, size_t *size) {
    return image_tiff_encode(rgba, width, height, 1, out, size);
}

int image_writer_write(const char *path, const unsigned char *rgba, int width, int height, int bits, int quality) {
    const char *ext = extension_of(path);
    if (rgba == NULL || width <= 0 || height <= 0) return 0;
    if (quality < 1) quality = 1;
    if (quality > 100) quality = 100;
    if (strcasecmp(ext, "jpg") == 0 || strcasecmp(ext, "jpeg") == 0) {
        unsigned char *rgb = flatten_on_white(rgba, width, height);
        if (rgb == NULL) return 0;
        int ok = stbi_write_jpg(path, width, height, 3, rgb, quality) != 0;
        free(rgb);
        return ok;
    }
    if (strcasecmp(ext, "tif") == 0 || strcasecmp(ext, "tiff") == 0) return write_encoded(path, encode_tiff_plain, rgba, width, height);
    if (strcasecmp(ext, "gif") == 0) return write_encoded(path, image_gif_encode, rgba, width, height);
    if (strcasecmp(ext, "psd") == 0) return write_encoded(path, image_psd_encode, rgba, width, height);
    if (strcasecmp(ext, "webp") == 0) {
        unsigned char *data = NULL;
        size_t size = 0;
        if (!image_webp_encode(rgba, width, height, quality, &data, &size)) return 0;
        int ok = write_buffer(path, data, size);
        image_webp_free(data);
        return ok;
    }
    if (strcasecmp(ext, "hdr") == 0) {
        float *pixels = malloc((size_t)width * (size_t)height * 3 * sizeof(float));
        if (pixels == NULL) return 0;
        for (size_t i = 0; i < (size_t)width * (size_t)height; i++)
            for (int c = 0; c < 3; c++) {
                float v = rgba[i * 4 + (size_t)c] / 255.0f;
                pixels[i * 3 + (size_t)c] = powf(v, 2.2f);
            }
        int ok = stbi_write_hdr(path, width, height, 3, pixels) != 0;
        free(pixels);
        return ok;
    }
    if (strcasecmp(ext, "png") == 0) return stbi_write_png(path, width, height, 4, rgba, width * 4) != 0;
    if (strcasecmp(ext, "tga") == 0) return stbi_write_tga(path, width, height, 4, rgba) != 0;
    if (strcasecmp(ext, "bmp") == 0) {
        unsigned char *rgb = flatten_on_white(rgba, width, height);
        if (rgb == NULL) return 0;
        int ok = stbi_write_bmp(path, width, height, 3, rgb) != 0;
        free(rgb);
        return ok;
    }
    rebax_tim_encode_options_t options;
    unsigned char head[4];
    rebax_tim_encode_options_default(&options);
    if (is_tim2(ext) || (is_tim1(ext) && file_head(path, head, 4) && memcmp(head, "TIM2", 4) == 0)) {
        rebax_tim2_format_t format = bits == 4 ? REBAX_TIM2_4BIT : bits == 8 ? REBAX_TIM2_8BIT : bits == 16 ? REBAX_TIM2_16BIT : bits == 24 ? REBAX_TIM2_24BIT : REBAX_TIM2_32BIT;
        return rebax_tim2_encode_file(path, rgba, width, height, format, &options) != 0;
    }
    if (is_tim1(ext)) {
        rebax_tim1_format_t format = bits == 4 ? REBAX_TIM1_4BIT : bits == 8 ? REBAX_TIM1_8BIT : bits == 16 ? REBAX_TIM1_16BIT : REBAX_TIM1_24BIT;
        return rebax_tim_encode_file(path, rgba, width, height, format, &options) != 0;
    }
    return 0;
}
