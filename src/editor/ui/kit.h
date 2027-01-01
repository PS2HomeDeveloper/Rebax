/*
 *  ____  _____ ____    _    __  __
 * |  _ \| ____| __ )  / \   \ \/ /
 * | |_) | _| | _ \ / _ \   \  /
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

#ifndef KIT_H
#define KIT_H

#include "editor/ui/theme.h"

float ui_kit_anim_value(unsigned key, int target);
ui_color_t ui_kit_blend(ui_color_t a, ui_color_t b, float t);

int ui_kit_text_width(const char *text, int size);
int ui_kit_text_height(const char *text, int size);

void ui_kit_text(const char *text, int size, int x, int y, int r, int g, int b);

void ui_kit_rect(int x, int y, int w, int h, int radius, int r, int g, int b);
void ui_kit_spinner(int center_x, int center_y, int radius);

void ui_kit_circle(int x, int y, int diameter, int r, int g, int b);

void ui_kit_outline(int x, int y, int w, int h, int radius, int r, int g, int b);

typedef enum { UI_BUTTON_NORMAL = 0, UI_BUTTON_PRIMARY = 1, UI_BUTTON_DANGER = 2 } ui_button_style_t;

#define UI_KIT_BUTTON_H 32

int ui_kit_button_width(const char *text);
void ui_kit_button_styled(const char *text, int x, int y, int w, int h, int enabled, ui_button_style_t style);
void ui_kit_button(const char *text, int x, int y, int w, int h, int enabled, int primary);

void ui_kit_fit_text_weight(const char *text, int weight, int size, int max_w, char *out, int out_size);
void ui_kit_fit_text(const char *text, int size, int max_w, char *out, int out_size);

int ui_kit_hover(int x, int y, int w, int h);

int ui_kit_clicked(int x, int y, int w, int h);

void ui_kit_fill_corners(int x, int y, int w, int h, int radius, int round_top, int round_bottom,
                         int r, int g, int b, int a);
void ui_kit_round_box(int x, int y, int w, int h, int radius,
                      int fill_r, int fill_g, int fill_b, int border_r, int border_g, int border_b);
void ui_kit_mask_bottom_corners(int x, int y, int w, int h, int radius);
void ui_kit_chip(const char *text, int size, int x, int y, int w, int h, int chosen);
float ui_kit_approach(float current, float target, float per_second);

void ui_kit_shutdown(void);

#endif
