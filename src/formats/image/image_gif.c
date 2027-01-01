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

#include "formats/image/image_gif.h"
#include "libraries/bytes/byte_buffer.h"
#include "formats/tim/tim_internal.h"

typedef struct {
    byte_buf_t *out;
    unsigned char block[255];
    int block_size;
    uint32_t bits;
    int bit_count;
} lzw_writer_t;

static void flush_block(lzw_writer_t *w) {
    if (w->block_size > 0) {
        byte_buf_u8(w->out, w->block_size);
        byte_buf_put(w->out, w->block, (size_t)w->block_size);
        w->block_size = 0;
    }
}

static void emit(lzw_writer_t *w, int code, int width) {
    w->bits |= (uint32_t)code << w->bit_count;
    w->bit_count += width;
    while (w->bit_count >= 8) {
        w->block[w->block_size++] = (unsigned char)(w->bits & 255);
        w->bits >>= 8;
        w->bit_count -= 8;
        if (w->block_size == 255) flush_block(w);
    }
}

static void lzw_compress(byte_buf_t *out, const unsigned char *indices, size_t count, int min_code_size) {
    lzw_writer_t w;
    int clear = 1 << min_code_size, end = clear + 1, next = end + 1, width = min_code_size + 1;
    int32_t *table = (int32_t *)malloc(sizeof(int32_t) * 5003 * 2);
    int prefix;
    size_t i;
    memset(&w, 0, sizeof(w));
    w.out = out;
    if (table == NULL) { out->failed = 1; return; }
    for (i = 0; i < 5003; i++) table[i * 2] = -1;
    emit(&w, clear, width);
    prefix = indices[0];
    for (i = 1; i < count; i++) {
        int c = indices[i];
        uint32_t key = ((uint32_t)prefix << 8) | (uint32_t)c;
        uint32_t slot = (key * 2654435761u) % 5003u;
        int found = -1;
        while (table[slot * 2] != -1) {
            if (table[slot * 2] == (int32_t)key) { found = table[slot * 2 + 1]; break; }
            slot = (slot + 1) % 5003u;
        }
        if (found >= 0) {
            prefix = found;
            continue;
        }
        emit(&w, prefix, width);
        if (next < 4096) {
            table[slot * 2] = (int32_t)key;
            table[slot * 2 + 1] = next;
            if (next == (1 << width)) width++;
            next++;
        } else {
            emit(&w, clear, width);
            for (size_t k = 0; k < 5003; k++) table[k * 2] = -1;
            next = end + 1;
            width = min_code_size + 1;
        }
        prefix = c;
    }
    emit(&w, prefix, width);
    emit(&w, end, width);
    if (w.bit_count > 0) {
        w.block[w.block_size++] = (unsigned char)(w.bits & 255);
        if (w.block_size == 255) flush_block(&w);
    }
    flush_block(&w);
    free(table);
}

int image_gif_encode(const unsigned char *rgba, int width, int height, unsigned char **out, size_t *out_size) {
    size_t count = (size_t)width * (size_t)height, i;
    int transparent = 0, colors, palette_size, bits = 1, ok = 0;
    unsigned char *work = NULL, *indices = NULL, *palette = NULL;
    byte_buf_t b;
    if (rgba == NULL || width <= 0 || height <= 0 || width > 65535 || height > 65535 || out == NULL || out_size == NULL) return 0;
    for (i = 0; i < count; i++)
        if (rgba[i * 4 + 3] < 128) { transparent = 1; break; }
    work = (unsigned char *)malloc(count * 4);
    if (work == NULL) return 0;
    memcpy(work, rgba, count * 4);
    for (i = 0; i < count; i++) work[i * 4 + 3] = 255;
    colors = transparent ? 255 : 256;
    if (!tim_quantize(work, width, height, colors, 1, &indices, &palette)) { free(work); return 0; }
    palette_size = colors + (transparent ? 1 : 0);
    while ((1 << bits) < palette_size) bits++;
    if (bits < 2) bits = 2;
    if (transparent)
        for (i = 0; i < count; i++)
            if (rgba[i * 4 + 3] < 128) indices[i] = (unsigned char)colors;
    byte_buf_init(&b);
    byte_buf_put(&b, "GIF89a", 6);
    byte_buf_u16(&b, width);
    byte_buf_u16(&b, height);
    byte_buf_u8(&b, 0x80 | 0x70 | (bits - 1));
    byte_buf_u8(&b, transparent ? colors : 0);
    byte_buf_u8(&b, 0);
    for (i = 0; i < (size_t)(1 << bits); i++) {
        unsigned char rgb[3] = { 0, 0, 0 };
        if ((int)i < colors) { rgb[0] = palette[i * 4]; rgb[1] = palette[i * 4 + 1]; rgb[2] = palette[i * 4 + 2]; }
        byte_buf_put(&b, rgb, 3);
    }
    if (transparent) {
        byte_buf_u8(&b, 0x21); byte_buf_u8(&b, 0xF9); byte_buf_u8(&b, 4);
        byte_buf_u8(&b, 1); byte_buf_u16(&b, 0); byte_buf_u8(&b, colors); byte_buf_u8(&b, 0);
    }
    byte_buf_u8(&b, 0x2C);
    byte_buf_u16(&b, 0); byte_buf_u16(&b, 0); byte_buf_u16(&b, width); byte_buf_u16(&b, height);
    byte_buf_u8(&b, 0);
    byte_buf_u8(&b, bits);
    lzw_compress(&b, indices, count, bits);
    byte_buf_u8(&b, 0);
    byte_buf_u8(&b, 0x3B);
    if (!b.failed) {
        *out = b.data;
        *out_size = b.size;
        ok = 1;
    } else {
        free(b.data);
    }
    free(work);
    free(indices);
    free(palette);
    return ok;
}
