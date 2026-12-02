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

#ifndef FORMATS_IMAGE_OPS_H
#define FORMATS_IMAGE_OPS_H

unsigned char *image_ops_rotate90(const unsigned char *px, int w, int h, int clockwise);
void image_ops_flip(unsigned char *px, int w, int h, int horizontal);
unsigned char *image_ops_crop(const unsigned char *px, int w, int h, int x, int y, int cw, int ch);
unsigned char *image_ops_resize(const unsigned char *px, int w, int h, int nw, int nh, int smooth);
void image_ops_brightness(unsigned char *px, int w, int h, const int *rect, int amount);
void image_ops_contrast(unsigned char *px, int w, int h, const int *rect, float factor);
void image_ops_saturation(unsigned char *px, int w, int h, const int *rect, float factor);
void image_ops_grayscale(unsigned char *px, int w, int h, const int *rect);
void image_ops_invert(unsigned char *px, int w, int h, const int *rect);
void image_ops_blur(unsigned char *px, int w, int h, const int *rect);
void image_ops_sharpen(unsigned char *px, int w, int h, const int *rect);
void image_ops_fill(unsigned char *px, int w, int h, int x, int y, const unsigned char *color, int tolerance);
void image_ops_dot(unsigned char *px, int w, int h, int cx, int cy, int size, const unsigned char *color);
void image_ops_line(unsigned char *px, int w, int h, int x0, int y0, int x1, int y1, int size, const unsigned char *color);
int image_ops_count_colors(const unsigned char *px, int w, int h, int limit);

#endif
