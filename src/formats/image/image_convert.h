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

#ifndef IMAGE_CONVERT_H
#define IMAGE_CONVERT_H

#define IMAGE_REPORT_LINES 8
#define IMAGE_REPORT_WIDTH 160

enum {
    IMAGE_TARGET_PNG,
    IMAGE_TARGET_JPG,
    IMAGE_TARGET_BMP,
    IMAGE_TARGET_TGA,
    IMAGE_TARGET_GIF,
    IMAGE_TARGET_TIF,
    IMAGE_TARGET_WEBP,
    IMAGE_TARGET_PSD,
    IMAGE_TARGET_HDR,
    IMAGE_TARGET_TIM,
    IMAGE_TARGET_TM2,
    IMAGE_TARGET_COUNT
};

typedef struct {
    int ok;
    int width, height;
    int has_alpha;
    int colors;
    int frames;
    long file_size;
    char format[16];
} image_info_t;

typedef struct {
    int count;
    char lines[IMAGE_REPORT_LINES][IMAGE_REPORT_WIDTH];
} image_report_t;

typedef struct {
    int percent;
    int quality;
    int depth;
} image_convert_options_t;

const char *image_convert_target_name(int target);
const char *image_convert_target_extension(int target);
int image_convert_target_of(const char *path);
int image_convert_has_quality(int target);
int image_convert_has_depth(int target);
void image_convert_options_default(int target, image_convert_options_t *options);
void image_convert_info(const char *path, image_info_t *info);
int image_convert_run(const char *source, int target, const image_convert_options_t *options, char *out_path, int out_size, image_report_t *report);

#endif
