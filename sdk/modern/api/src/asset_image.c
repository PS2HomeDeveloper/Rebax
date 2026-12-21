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
 * Licensed under the MIT License.
 * See the LICENSE file for details.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL2/SDL.h>
#include "asset_image.h"
#include "rebax_project_config.h"

#include "image_decode.h"

static unsigned char *read_plain_file(const char *path, size_t *out_size) {
    FILE *file = fopen(path, "rb");
    if (file == NULL) return NULL;
    size_t capacity = 65536, used = 0;
    unsigned char *data = (unsigned char *)malloc(capacity);
    while (data != NULL) {
        if (used == capacity) {
            unsigned char *grown = capacity > 0x3fffffff ? NULL : (unsigned char *)realloc(data, capacity * 2);
            if (grown == NULL) {
                free(data);
                data = NULL;
                break;
            }
            data = grown;
            capacity *= 2;
        }
        size_t got = fread(data + used, 1, capacity - used, file);
        if (got == 0) break;
        used += got;
    }
    fclose(file);
    if (data == NULL || used == 0) {
        free(data);
        return NULL;
    }
    *out_size = used;
    return data;
}

static unsigned char *read_file(const char *path, size_t *out_size) {
    SDL_RWops *file = SDL_RWFromFile(path, "rb");
    if (file == NULL) return NULL;
    size_t capacity = 65536, used = 0;
    unsigned char *data = (unsigned char *)malloc(capacity);
    while (data != NULL) {
        if (used == capacity) {
            if (capacity > 0x3fffffff) {
                free(data);
                data = NULL;
                break;
            }
            unsigned char *grown = (unsigned char *)realloc(data, capacity * 2);
            if (grown == NULL) {
                free(data);
                data = NULL;
                break;
            }
            data = grown;
            capacity *= 2;
        }
        size_t got = SDL_RWread(file, data + used, 1, capacity - used);
        if (got == 0) break;
        used += got;
    }
    SDL_RWclose(file);
    if (data == NULL || used == 0) {
        free(data);
        return NULL;
    }
    *out_size = used;
    return data;
}

static unsigned char *read_asset(const char *project_path, const char *relative, size_t *size) {
    const char *run_assets = rebax_project_config.run_assets;
    unsigned char *data = NULL;
    if (run_assets != NULL && run_assets[0] != '\0') {
        size_t length = strlen(run_assets) + strlen(relative) + 2;
        char *full = (char *)malloc(length);
        if (full != NULL) {
            snprintf(full, length, "%s/%s", run_assets, relative);
            data = read_plain_file(full, size);
            free(full);
        }
        if (data == NULL) fprintf(stderr, "Rebax: asset not found: %s\n", project_path);
        return data;
    }
    char *base = SDL_GetBasePath();
    if (base != NULL) {
        size_t length = strlen(base) + strlen(relative) + 16;
        char *full = (char *)malloc(length);
        if (full != NULL) {
            SDL_snprintf(full, length, "%sassets/%s", base, relative);
            data = read_file(full, size);
            free(full);
        }
        SDL_free(base);
    }
    if (data == NULL) data = read_file(relative, size);
    if (data == NULL && relative != project_path) data = read_file(project_path, size);
    if (data == NULL) SDL_Log("Rebax: asset not found: %s", project_path);
    return data;
}

unsigned char *asset_image_load(const char *project_path, int *out_width, int *out_height) {
    if (project_path == NULL || project_path[0] == '\0' || out_width == NULL || out_height == NULL) return NULL;
    const char *relative = project_path;
    const char *marker = strstr(relative, "/assets/");
    if (marker != NULL) relative = marker + 1;
    if (strncmp(relative, "assets/", 7) == 0) relative += 7;
    size_t size = 0;
    unsigned char *data = read_asset(project_path, relative, &size);
    if (data == NULL) return NULL;
    unsigned char *pixels = rebax_image_decode(data, (int)size, out_width, out_height);
    free(data);
    if (pixels == NULL) SDL_Log("Rebax: image format not supported or file is damaged: %s", project_path);
    return pixels;
}

void asset_image_free(unsigned char *pixels) {
    if (pixels != NULL) rebax_image_pixels_free(pixels);
}
