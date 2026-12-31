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

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "formats/image_formats.h"

static const char *const MODERN_FORMATS[] = { "png", "jpg", "jpeg", "bmp", "tga", "gif", "psd", "hdr" };
static const char *const PS2_FORMATS[] = { "tm2", "tim2", "raw", "tim", "png", "jpg", "jpeg", "bmp", "tga", "tif", "tiff" };
static const char *const PS1_FORMATS[] = { "tim", "png", "jpg", "jpeg", "bmp", "tga" };
static const char *const ALL_FORMATS[] = { "png", "jpg", "jpeg", "bmp", "tga", "gif", "psd", "hdr", "tif", "tiff", "webp", "raw", "tm2", "tim2", "tim" };

#define COUNT_OF(a) ((int)(sizeof(a) / sizeof((a)[0])))

static const char *const *list_for(project_type_t type, int *count) {
    switch (type) {
        case PROJECT_TYPE_PS2: *count = COUNT_OF(PS2_FORMATS); return PS2_FORMATS;
        case PROJECT_TYPE_PS1: *count = COUNT_OF(PS1_FORMATS); return PS1_FORMATS;
        default: *count = COUNT_OF(MODERN_FORMATS); return MODERN_FORMATS;
    }
}

static const char *extension_of(const char *path) {
    const char *dot = path != NULL ? strrchr(path, '.') : NULL;
    return dot != NULL && dot[1] != '\0' ? dot + 1 : NULL;
}

int image_formats_count(project_type_t type) {
    int count;
    list_for(type, &count);
    return count;
}

const char *image_formats_extension(project_type_t type, int index) {
    int count;
    const char *const *list = list_for(type, &count);
    return index >= 0 && index < count ? list[index] : NULL;
}

const char **image_formats_extensions(project_type_t type) {
    int count;
    return (const char **)list_for(type, &count);
}

int image_formats_supported(project_type_t type, const char *path) {
    const char *ext = extension_of(path);
    int count;
    const char *const *list = list_for(type, &count);
    if (ext == NULL) return 0;
    for (int i = 0; i < count; i++) if (strcasecmp(ext, list[i]) == 0) return 1;
    return 0;
}

int image_formats_needs_conversion(project_type_t type, const char *path) {
    const char *ext = extension_of(path);
    if (ext == NULL || type != PROJECT_TYPE_PS1) return 0;
    return image_formats_supported(type, path) && strcasecmp(ext, "tim") != 0;
}

int image_formats_is_image(const char *path) {
    const char *ext = extension_of(path);
    if (ext == NULL) return 0;
    for (int i = 0; i < COUNT_OF(ALL_FORMATS); i++) if (strcasecmp(ext, ALL_FORMATS[i]) == 0) return 1;
    return 0;
}

unsigned image_formats_decoder_for_path(const char *path) {
    const char *ext = extension_of(path);
    if (ext == NULL) return 0;
    if (strcasecmp(ext, "png") == 0) return IMAGE_DECODER_PNG;
    if (strcasecmp(ext, "jpg") == 0 || strcasecmp(ext, "jpeg") == 0) return IMAGE_DECODER_JPEG;
    if (strcasecmp(ext, "bmp") == 0) return IMAGE_DECODER_BMP;
    if (strcasecmp(ext, "tga") == 0) return IMAGE_DECODER_TGA;
    if (strcasecmp(ext, "gif") == 0) return IMAGE_DECODER_GIF;
    if (strcasecmp(ext, "psd") == 0) return IMAGE_DECODER_PSD;
    if (strcasecmp(ext, "hdr") == 0) return IMAGE_DECODER_HDR;
    return 0;
}

static unsigned scan(const char *folder, int depth) {
    DIR *dir = opendir(folder);
    unsigned found = 0;
    if (dir == NULL) return 0;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] == '.') continue;
        char full[2048];
        struct stat st;
        snprintf(full, sizeof(full), "%s/%s", folder, entry->d_name);
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) { if (depth < 24) found |= scan(full, depth + 1); }
        else found |= image_formats_decoder_for_path(entry->d_name);
    }
    closedir(dir);
    return found;
}

unsigned image_formats_scan_decoders(const char *folder) {
    return scan(folder, 0);
}
