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
#include <stdlib.h>
#include <string.h>

#include "formats/image_ops.h"

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void region(const int *rect, int w, int h, int *x0, int *y0, int *x1, int *y1) {
    if (rect == NULL) { *x0 = 0; *y0 = 0; *x1 = w; *y1 = h; return; }
    *x0 = clampi(rect[0], 0, w);
    *y0 = clampi(rect[1], 0, h);
    *x1 = clampi(rect[0] + rect[2], 0, w);
    *y1 = clampi(rect[1] + rect[3], 0, h);
}

unsigned char *image_ops_rotate90(const unsigned char *px, int w, int h, int clockwise) {
    unsigned char *out = malloc((size_t)w * (size_t)h * 4);
    if (out == NULL) return NULL;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int nx = clockwise ? h - 1 - y : y;
            int ny = clockwise ? x : w - 1 - x;
            memcpy(out + ((size_t)ny * (size_t)h + (size_t)nx) * 4, px + ((size_t)y * (size_t)w + (size_t)x) * 4, 4);
        }
    return out;
}

void image_ops_flip(unsigned char *px, int w, int h, int horizontal) {
    unsigned char tmp[4];
    if (horizontal) {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w / 2; x++) {
                unsigned char *a = px + ((size_t)y * (size_t)w + (size_t)x) * 4;
                unsigned char *b = px + ((size_t)y * (size_t)w + (size_t)(w - 1 - x)) * 4;
                memcpy(tmp, a, 4); memcpy(a, b, 4); memcpy(b, tmp, 4);
            }
    } else {
        for (int y = 0; y < h / 2; y++)
            for (int x = 0; x < w; x++) {
                unsigned char *a = px + ((size_t)y * (size_t)w + (size_t)x) * 4;
                unsigned char *b = px + ((size_t)(h - 1 - y) * (size_t)w + (size_t)x) * 4;
                memcpy(tmp, a, 4); memcpy(a, b, 4); memcpy(b, tmp, 4);
            }
    }
}

unsigned char *image_ops_crop(const unsigned char *px, int w, int h, int x, int y, int cw, int ch) {
    int x0 = clampi(x, 0, w), y0 = clampi(y, 0, h), x1 = clampi(x + cw, 0, w), y1 = clampi(y + ch, 0, h);
    if (x1 <= x0 || y1 <= y0) return NULL;
    int nw = x1 - x0, nh = y1 - y0;
    unsigned char *out = malloc((size_t)nw * (size_t)nh * 4);
    if (out == NULL) return NULL;
    for (int row = 0; row < nh; row++)
        memcpy(out + (size_t)row * (size_t)nw * 4, px + ((size_t)(y0 + row) * (size_t)w + (size_t)x0) * 4, (size_t)nw * 4);
    return out;
}

unsigned char *image_ops_resize(const unsigned char *px, int w, int h, int nw, int nh, int smooth) {
    if (nw <= 0 || nh <= 0 || nw > 16384 || nh > 16384) return NULL;
    unsigned char *out = malloc((size_t)nw * (size_t)nh * 4);
    if (out == NULL) return NULL;
    for (int y = 0; y < nh; y++) {
        for (int x = 0; x < nw; x++) {
            unsigned char *dst = out + ((size_t)y * (size_t)nw + (size_t)x) * 4;
            if (!smooth) {
                int sx = clampi((int)(((long long)x * w) / nw), 0, w - 1), sy = clampi((int)(((long long)y * h) / nh), 0, h - 1);
                memcpy(dst, px + ((size_t)sy * (size_t)w + (size_t)sx) * 4, 4);
                continue;
            }
            float fx = ((float)x + 0.5f) * (float)w / (float)nw - 0.5f, fy = ((float)y + 0.5f) * (float)h / (float)nh - 0.5f;
            int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
            float tx = fx - (float)x0, ty = fy - (float)y0;
            int xa = clampi(x0, 0, w - 1), xb = clampi(x0 + 1, 0, w - 1), ya = clampi(y0, 0, h - 1), yb = clampi(y0 + 1, 0, h - 1);
            const unsigned char *p00 = px + ((size_t)ya * (size_t)w + (size_t)xa) * 4, *p10 = px + ((size_t)ya * (size_t)w + (size_t)xb) * 4;
            const unsigned char *p01 = px + ((size_t)yb * (size_t)w + (size_t)xa) * 4, *p11 = px + ((size_t)yb * (size_t)w + (size_t)xb) * 4;
            for (int c = 0; c < 4; c++) {
                float top = (float)p00[c] * (1.0f - tx) + (float)p10[c] * tx;
                float bottom = (float)p01[c] * (1.0f - tx) + (float)p11[c] * tx;
                dst[c] = (unsigned char)clampi((int)(top * (1.0f - ty) + bottom * ty + 0.5f), 0, 255);
            }
        }
    }
    return out;
}

void image_ops_brightness(unsigned char *px, int w, int h, const int *rect, int amount) {
    int x0, y0, x1, y1;
    region(rect, w, h, &x0, &y0, &x1, &y1);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            unsigned char *p = px + ((size_t)y * (size_t)w + (size_t)x) * 4;
            for (int c = 0; c < 3; c++) p[c] = (unsigned char)clampi(p[c] + amount, 0, 255);
        }
}

void image_ops_contrast(unsigned char *px, int w, int h, const int *rect, float factor) {
    int x0, y0, x1, y1;
    region(rect, w, h, &x0, &y0, &x1, &y1);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            unsigned char *p = px + ((size_t)y * (size_t)w + (size_t)x) * 4;
            for (int c = 0; c < 3; c++) p[c] = (unsigned char)clampi((int)(((float)p[c] - 128.0f) * factor + 128.0f + 0.5f), 0, 255);
        }
}

void image_ops_saturation(unsigned char *px, int w, int h, const int *rect, float factor) {
    int x0, y0, x1, y1;
    region(rect, w, h, &x0, &y0, &x1, &y1);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            unsigned char *p = px + ((size_t)y * (size_t)w + (size_t)x) * 4;
            float gray = 0.299f * (float)p[0] + 0.587f * (float)p[1] + 0.114f * (float)p[2];
            for (int c = 0; c < 3; c++) p[c] = (unsigned char)clampi((int)(gray + ((float)p[c] - gray) * factor + 0.5f), 0, 255);
        }
}

void image_ops_grayscale(unsigned char *px, int w, int h, const int *rect) {
    image_ops_saturation(px, w, h, rect, 0.0f);
}

void image_ops_invert(unsigned char *px, int w, int h, const int *rect) {
    int x0, y0, x1, y1;
    region(rect, w, h, &x0, &y0, &x1, &y1);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            unsigned char *p = px + ((size_t)y * (size_t)w + (size_t)x) * 4;
            for (int c = 0; c < 3; c++) p[c] = (unsigned char)(255 - p[c]);
        }
}

static void convolve(unsigned char *px, int w, int h, const int *rect, const int kernel[9], int divisor) {
    int x0, y0, x1, y1;
    region(rect, w, h, &x0, &y0, &x1, &y1);
    unsigned char *copy = malloc((size_t)w * (size_t)h * 4);
    if (copy == NULL) return;
    memcpy(copy, px, (size_t)w * (size_t)h * 4);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            int sum[4] = {0, 0, 0, 0};
            for (int ky = -1; ky <= 1; ky++)
                for (int kx = -1; kx <= 1; kx++) {
                    int sx = clampi(x + kx, 0, w - 1), sy = clampi(y + ky, 0, h - 1);
                    const unsigned char *s = copy + ((size_t)sy * (size_t)w + (size_t)sx) * 4;
                    int k = kernel[(ky + 1) * 3 + (kx + 1)];
                    for (int c = 0; c < 4; c++) sum[c] += s[c] * k;
                }
            unsigned char *d = px + ((size_t)y * (size_t)w + (size_t)x) * 4;
            for (int c = 0; c < 4; c++) d[c] = (unsigned char)clampi(sum[c] / divisor, 0, 255);
        }
    free(copy);
}

void image_ops_blur(unsigned char *px, int w, int h, const int *rect) {
    static const int kernel[9] = {1, 2, 1, 2, 4, 2, 1, 2, 1};
    convolve(px, w, h, rect, kernel, 16);
}

void image_ops_sharpen(unsigned char *px, int w, int h, const int *rect) {
    static const int kernel[9] = {0, -1, 0, -1, 5, -1, 0, -1, 0};
    convolve(px, w, h, rect, kernel, 1);
}

static int close_enough(const unsigned char *a, const unsigned char *b, int tolerance) {
    for (int c = 0; c < 4; c++) if (abs((int)a[c] - (int)b[c]) > tolerance) return 0;
    return 1;
}

void image_ops_fill(unsigned char *px, int w, int h, int x, int y, const unsigned char *color, int tolerance) {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    unsigned char target[4];
    memcpy(target, px + ((size_t)y * (size_t)w + (size_t)x) * 4, 4);
    if (memcmp(target, color, 4) == 0) return;
    size_t total = (size_t)w * (size_t)h;
    unsigned char *seen = calloc(total, 1);
    int *stack = malloc(total * sizeof(int));
    if (seen == NULL || stack == NULL) { free(seen); free(stack); return; }
    size_t top = 0;
    stack[top++] = y * w + x;
    seen[(size_t)y * (size_t)w + (size_t)x] = 1;
    while (top > 0) {
        int index = stack[--top];
        int cx = index % w, cy = index / w;
        unsigned char *p = px + (size_t)index * 4;
        if (!close_enough(p, target, tolerance)) continue;
        memcpy(p, color, 4);
        static const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
        for (int k = 0; k < 4; k++) {
            int nx = cx + dx[k], ny = cy + dy[k];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
            size_t ni = (size_t)ny * (size_t)w + (size_t)nx;
            if (seen[ni]) continue;
            seen[ni] = 1;
            stack[top++] = (int)ni;
        }
    }
    free(seen);
    free(stack);
}

void image_ops_dot(unsigned char *px, int w, int h, int cx, int cy, int size, const unsigned char *color) {
    int half = size / 2;
    for (int y = cy - half; y < cy - half + size; y++)
        for (int x = cx - half; x < cx - half + size; x++)
            if (x >= 0 && y >= 0 && x < w && y < h) memcpy(px + ((size_t)y * (size_t)w + (size_t)x) * 4, color, 4);
}

void image_ops_line(unsigned char *px, int w, int h, int x0, int y0, int x1, int y1, int size, const unsigned char *color) {
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        image_ops_dot(px, w, h, x0, y0, size, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

int image_ops_count_colors(const unsigned char *px, int w, int h, int limit) {
    unsigned *seen = malloc((size_t)limit * sizeof(unsigned));
    int count = 0;
    if (seen == NULL) return limit;
    size_t total = (size_t)w * (size_t)h;
    for (size_t i = 0; i < total && count < limit; i++) {
        unsigned v = (unsigned)px[i * 4] | ((unsigned)px[i * 4 + 1] << 8) | ((unsigned)px[i * 4 + 2] << 16) | ((unsigned)px[i * 4 + 3] << 24);
        int found = 0;
        for (int k = 0; k < count; k++) if (seen[k] == v) { found = 1; break; }
        if (!found) seen[count++] = v;
    }
    free(seen);
    return count;
}
