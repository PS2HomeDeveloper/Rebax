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

#ifndef IMAGE_LOADER_H
#define IMAGE_LOADER_H

#include <stddef.h>

unsigned char *image_loader_editor_load(const char *path, int *out_width, int *out_height,
                                         int raw_width, int raw_height, int raw_psm);
unsigned char *image_loader_decode_memory(const unsigned char *bytes, size_t size, int *out_width, int *out_height);

#endif
