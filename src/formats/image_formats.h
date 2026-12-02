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

#ifndef FORMATS_IMAGE_FORMATS_H
#define FORMATS_IMAGE_FORMATS_H

#include "project/project_types.h"

enum {
    IMAGE_DECODER_PNG = 1 << 0,
    IMAGE_DECODER_JPEG = 1 << 1,
    IMAGE_DECODER_BMP = 1 << 2,
    IMAGE_DECODER_TGA = 1 << 3,
    IMAGE_DECODER_GIF = 1 << 4,
    IMAGE_DECODER_PSD = 1 << 5,
    IMAGE_DECODER_HDR = 1 << 6
};

int image_formats_count(project_type_t type);
const char *image_formats_extension(project_type_t type, int index);
const char **image_formats_extensions(project_type_t type);
int image_formats_supported(project_type_t type, const char *path);
int image_formats_needs_conversion(project_type_t type, const char *path);
int image_formats_is_image(const char *path);
unsigned image_formats_decoder_for_path(const char *path);
unsigned image_formats_scan_decoders(const char *folder);

#endif
