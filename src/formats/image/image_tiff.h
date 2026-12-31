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

#ifndef IMAGE_TIFF_H
#define IMAGE_TIFF_H

#include <stddef.h>

unsigned char *image_tiff_decode(const unsigned char *data, size_t size, int *width, int *height);
int image_tiff_encode(const unsigned char *rgba, int width, int height, int compress, unsigned char **out, size_t *out_size);

#endif
