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

#include <stdlib.h>

#include "formats/image/image_webp.h"
#include "libwebp/src/webp/decode.h"
#include "libwebp/src/webp/encode.h"

unsigned char *image_webp_decode(const unsigned char *data, size_t size, int *width, int *height) {
    unsigned char *pixels = WebPDecodeRGBA(data, size, width, height);
    size_t bytes;
    unsigned char *copy;
    if (pixels == NULL) return NULL;
    bytes = (size_t)(*width) * (size_t)(*height) * 4;
    copy = (unsigned char *)malloc(bytes);
    if (copy != NULL) {
        size_t i;
        for (i = 0; i < bytes; i++) copy[i] = pixels[i];
    }
    WebPFree(pixels);
    return copy;
}

int image_webp_encode(const unsigned char *rgba, int width, int height, int quality, unsigned char **out, size_t *out_size) {
    uint8_t *encoded = NULL;
    size_t size;
    if (rgba == NULL || width <= 0 || height <= 0 || width > WEBP_MAX_DIMENSION || height > WEBP_MAX_DIMENSION) return 0;
    if (quality >= 100) size = WebPEncodeLosslessRGBA(rgba, width, height, width * 4, &encoded);
    else size = WebPEncodeRGBA(rgba, width, height, width * 4, (float)(quality < 1 ? 1 : quality), &encoded);
    if (size == 0 || encoded == NULL) return 0;
    {
        unsigned char *copy = (unsigned char *)malloc(size);
        size_t i;
        if (copy == NULL) { WebPFree(encoded); return 0; }
        for (i = 0; i < size; i++) copy[i] = encoded[i];
        WebPFree(encoded);
        *out = copy;
        *out_size = size;
    }
    return 1;
}

void image_webp_free(void *data) {
    free(data);
}
