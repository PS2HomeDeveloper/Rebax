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

#ifndef VECTOR_DRAW_H
#define VECTOR_DRAW_H

void vd_begin(void);
void vd_end(void);

void vd_line(float x0, float y0, float x1, float y1, float thickness, int r, int g, int b, float alpha);
void vd_line_fade(float x0, float y0, float a0, float x1, float y1, float a1, float thickness, int r, int g, int b);
void vd_triangle(float x0, float y0, float x1, float y1, float x2, float y2, int r, int g, int b, float alpha);
void vd_triangle_flat(float x0, float y0, float x1, float y1, float x2, float y2, int r, int g, int b, float alpha);
void vd_circle(float cx, float cy, float radius, int r, int g, int b, float alpha);
void vd_ring(float cx, float cy, float radius, float thickness, int r, int g, int b, float alpha);
void vd_arrow(float x0, float y0, float x1, float y1, float thickness, float head_length, float head_width,
              int r, int g, int b, float alpha);

#endif
