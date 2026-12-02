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

#ifndef REBAX_IMAGE_DECODE_H
#define REBAX_IMAGE_DECODE_H

unsigned char *rebax_image_decode(const unsigned char *data, int size, int *width, int *height);
void rebax_image_pixels_free(unsigned char *pixels);

unsigned char *rebax_image_decode_png(const unsigned char *data, int size, int *width, int *height);
unsigned char *rebax_image_decode_jpeg(const unsigned char *data, int size, int *width, int *height);
unsigned char *rebax_image_decode_bmp(const unsigned char *data, int size, int *width, int *height);
unsigned char *rebax_image_decode_tga(const unsigned char *data, int size, int *width, int *height);
unsigned char *rebax_image_decode_gif(const unsigned char *data, int size, int *width, int *height);
unsigned char *rebax_image_decode_psd(const unsigned char *data, int size, int *width, int *height);
unsigned char *rebax_image_decode_hdr(const unsigned char *data, int size, int *width, int *height);

#endif
