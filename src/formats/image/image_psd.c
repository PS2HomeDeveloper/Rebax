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
#include <string.h>

#include "formats/image/image_psd.h"

static void be32(unsigned char *p, unsigned v) {
    p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v;
}

int image_psd_encode(const unsigned char *rgba, int width, int height, unsigned char **out, size_t *out_size) {
    size_t count = (size_t)width * (size_t)height, i, total = 26 + 4 + 4 + 4 + 2 + count * 4;
    unsigned char *file, *p;
    int c;
    if (rgba == NULL || width <= 0 || height <= 0 || width > 30000 || height > 30000 || out == NULL || out_size == NULL) return 0;
    file = (unsigned char *)calloc(total, 1);
    if (file == NULL) return 0;
    memcpy(file, "8BPS", 4);
    file[5] = 1;
    file[13] = 4;
    be32(file + 14, (unsigned)height);
    be32(file + 18, (unsigned)width);
    file[23] = 8;
    file[25] = 3;
    p = file + 26 + 12 + 2;
    for (c = 0; c < 4; c++)
        for (i = 0; i < count; i++) {
            unsigned v = rgba[i * 4 + (size_t)c], a = rgba[i * 4 + 3];
            *p++ = (unsigned char)(c == 3 ? v : (v * a + 255u * (255u - a) + 127u) / 255u);
        }
    *out = file;
    *out_size = total;
    return 1;
}
