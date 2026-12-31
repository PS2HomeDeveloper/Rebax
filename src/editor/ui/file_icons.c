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

#include <stddef.h>
#include <string.h>
#include <ctype.h>

#include <stdio.h>
#include "formats/image_formats.h"
#include "formats/model_formats.h"
#include "editor/ui/file_icons.h"
#include "editor/ui/icon_atlas.h"

static int ext_equals(const char *a, const char *b) {
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++;
        b++;
    }
    return *a == *b;
}

int file_icons_is_raster_image_ext(const char *ext) {
    char name[40];
    snprintf(name, sizeof(name), "x.%s", ext != NULL ? ext : "");
    return image_formats_is_image(name);
}

int file_icons_for_name(const char *file_name) {
    const char *dot = strrchr(file_name, '.');
    if (dot == NULL) return ICON_file;
    const char *ext = dot + 1;
    if (ext_equals(ext, "c"))   return ICON_file_c;
    if (ext_equals(ext, "h"))   return ICON_file_h;
    if (ext_equals(ext, "cpp")) return ICON_file_cpp;
    if (ext_equals(ext, "chh")) return ICON_file_chh;
    if (ext_equals(ext, "rscene")) return ICON_scene;
    if (file_icons_is_raster_image_ext(ext)) return ICON_broken_image;
    if (model_formats_is_model(file_name)) return ICON_file_model;
    if (ext_equals(ext, "wav") || ext_equals(ext, "mp3") || ext_equals(ext, "ogg"))
        return ICON_audio_file;
    return ICON_file;
}
