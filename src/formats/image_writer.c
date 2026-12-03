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
#include <strings.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb/image_write.h"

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

int image_writer_write(const char *path, const unsigned char *rgba, int width, int height, int bits) {
    const char *ext = extension_of(path);
    if (rgba == NULL || width <= 0 || height <= 0) return 0;
    if (strcasecmp(ext, "png") == 0) return stbi_write_png(path, width, height, 4, rgba, width * 4) != 0;
    if (strcasecmp(ext, "tga") == 0) return stbi_write_tga(path, width, height, 4, rgba) != 0;
    if (strcasecmp(ext, "bmp") == 0) {
        unsigned char *rgb = malloc((size_t)width * (size_t)height * 3);
        if (rgb == NULL) return 0;
        for (size_t i = 0; i < (size_t)width * (size_t)height; i++) memcpy(rgb + i * 3, rgba + i * 4, 3);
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
