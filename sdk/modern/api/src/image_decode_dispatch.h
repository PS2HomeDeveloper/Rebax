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

#ifndef REBAX_IMAGE_DECODE_DISPATCH_H
#define REBAX_IMAGE_DECODE_DISPATCH_H

#include <stddef.h>
#include "image_decode.h"

#ifdef REBAX_IMAGE_ALL
#define REBAX_IMAGE_PNG 1
#define REBAX_IMAGE_JPEG 1
#define REBAX_IMAGE_BMP 1
#define REBAX_IMAGE_TGA 1
#define REBAX_IMAGE_GIF 1
#define REBAX_IMAGE_PSD 1
#define REBAX_IMAGE_HDR 1
#else
#include "image_formats_config.h"
#endif

unsigned char *rebax_image_decode(const unsigned char *data, int size, int *width, int *height) {
    if (data == NULL || size < 4) return NULL;
#if REBAX_IMAGE_PNG
    if (data[0] == 0x89 && data[1] == 'P' && data[2] == 'N' && data[3] == 'G') return rebax_image_decode_png(data, size, width, height);
#endif
#if REBAX_IMAGE_JPEG
    if (data[0] == 0xFF && data[1] == 0xD8) return rebax_image_decode_jpeg(data, size, width, height);
#endif
#if REBAX_IMAGE_BMP
    if (data[0] == 'B' && data[1] == 'M') return rebax_image_decode_bmp(data, size, width, height);
#endif
#if REBAX_IMAGE_GIF
    if (data[0] == 'G' && data[1] == 'I' && data[2] == 'F') return rebax_image_decode_gif(data, size, width, height);
#endif
#if REBAX_IMAGE_PSD
    if (data[0] == '8' && data[1] == 'B' && data[2] == 'P' && data[3] == 'S') return rebax_image_decode_psd(data, size, width, height);
#endif
#if REBAX_IMAGE_HDR
    if (data[0] == '#' && data[1] == '?') return rebax_image_decode_hdr(data, size, width, height);
#endif
#if REBAX_IMAGE_TGA
    return rebax_image_decode_tga(data, size, width, height);
#else
    return NULL;
#endif
}

#endif
