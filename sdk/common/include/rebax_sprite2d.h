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
 * Licensed under the MIT License.
 * See the LICENSE file for details.
 */

#ifndef REBAX_SPRITE2D_H
#define REBAX_SPRITE2D_H

static inline void sprite2d_source_rect(int image_w, int image_h, int region, int rx, int ry, int rw, int rh,
                                        int frames_h, int frames_v, int frame, int out[4]) {
    int x = 0, y = 0, w = image_w, h = image_h;
    if (region) {
        if (rx < 0) rx = 0;
        if (ry < 0) ry = 0;
        if (rx >= image_w) rx = image_w - 1;
        if (ry >= image_h) ry = image_h - 1;
        x = rx;
        y = ry;
        w = rw > 0 ? rw : image_w - rx;
        h = rh > 0 ? rh : image_h - ry;
        if (x + w > image_w) w = image_w - x;
        if (y + h > image_h) h = image_h - y;
    }
    if (frames_h < 1) frames_h = 1;
    if (frames_v < 1) frames_v = 1;
    if (frames_h > 1 || frames_v > 1) {
        int fw = w / frames_h, fh = h / frames_v, total = frames_h * frames_v;
        if (frame < 0) frame = 0;
        frame %= total;
        x += (frame % frames_h) * fw;
        y += (frame / frames_h) * fh;
        w = fw;
        h = fh;
    }
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    out[0] = x;
    out[1] = y;
    out[2] = w;
    out[3] = h;
}

#endif
