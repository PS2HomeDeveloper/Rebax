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

#ifndef FORMATS_IMAGE_WRITER_H
#define FORMATS_IMAGE_WRITER_H

int image_writer_can_write(const char *path);
int image_writer_can_convert_to(const char *path);
int image_writer_is_indexed_format(const char *path);
int image_writer_detect_bits(const char *path);
int image_writer_write(const char *path, const unsigned char *rgba, int width, int height, int bits, int quality);

#endif
