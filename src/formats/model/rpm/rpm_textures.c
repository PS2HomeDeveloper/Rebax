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


#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "filesystem/path_utils.h"
#include "filesystem/rebax_fs.h"
#include "formats/image_loader.h"
#include "formats/image_ops.h"
#include "formats/image_writer.h"
#include "formats/model/rpm/rpm_textures.h"

static int fit_size(int size, int limit) {
    int lower = 1;
    while (lower * 2 <= size && lower * 2 <= limit) lower *= 2;
    if (lower < limit && lower * 2 <= limit && (size - lower) > (lower * 2 - size)) lower *= 2;
    return lower;
}

static unsigned char *load_pixels(const model_image_t *image, const char *source_dir, int *width, int *height) {
    char path[MODEL_PATH_MAX];
    if (image->data != NULL && image->size > 0) return image_loader_decode_memory(image->data, image->size, width, height);
    if (image->path[0] == '\0') return NULL;
    if (path_utils_is_absolute(image->path)) snprintf(path, sizeof(path), "%s", image->path);
    else path_utils_join(path, sizeof(path), source_dir, image->path);
    return image_loader_editor_load(path, width, height, 0, 0, 0);
}

static void free_image_bytes(model_image_t *image) {
    free(image->data);
    image->data = NULL;
    image->size = 0;
}

static int convert_one(model_image_t *image, const char *source_dir, const char *out_dir, const rpm_settings_t *s, int *resized, model_report_t *report) {
    int width = 0, height = 0, new_w, new_h;
    unsigned char *pixels = load_pixels(image, source_dir, &width, &height), *scaled;
    char stem[MODEL_NAME_MAX], file[MODEL_NAME_MAX], path[MODEL_PATH_MAX];
    const char *extension = rpm_texture_extension(s->platform);
    int n;
    if (pixels == NULL) {
        model_report_add(report, "The picture '%s' could not be found or read, so it was left as it is", image->name);
        return 0;
    }
    new_w = fit_size(width, s->tex_max);
    new_h = fit_size(height, s->tex_max);
    scaled = pixels;
    if (new_w != width || new_h != height) {
        scaled = image_ops_resize(pixels, width, height, new_w, new_h, 1);
        free(pixels);
        if (scaled == NULL) return 0;
        *resized = 1;
    }
    path_utils_basename_no_ext(image->name[0] != '\0' ? image->name : image->path, stem, sizeof(stem));
    if (stem[0] == '\0') snprintf(stem, sizeof(stem), "texture");
    snprintf(file, sizeof(file), "%s%s", stem, extension);
    path_utils_join(path, sizeof(path), out_dir, file);
    for (n = 1; rebax_fs_exists(path) && n < 1000; n++) {
        snprintf(file, sizeof(file), "%s_%d%s", stem, n, extension);
        path_utils_join(path, sizeof(path), out_dir, file);
    }
    if (!image_writer_write(path, scaled, new_w, new_h, s->tex_bits, 90)) {
        free(scaled);
        model_report_add(report, "The picture '%s' could not be saved", image->name);
        return 0;
    }
    free(scaled);
    snprintf(image->name, sizeof(image->name), "%s", file);
    snprintf(image->path, sizeof(image->path), "%s", file);
    free_image_bytes(image);
    return 1;
}

int rpm_textures_convert(model_scene_t *scene, const char *source_dir, const char *out_dir, const rpm_choice_t *choice, model_report_t *report) {
    rpm_settings_t s;
    char *wanted = (char *)calloc((size_t)(scene->image_count > 0 ? scene->image_count : 1), 1);
    int m, slot, i, converted = 0, resized = 0;
    if (wanted == NULL) return 0;
    rpm_settings_from_choice(choice, &s);
    for (m = 0; m < scene->material_count; m++)
        for (slot = 0; slot < MODEL_SLOT_COUNT; slot++) {
            int image = scene->materials[m].slots[slot].image;
            if (image >= 0 && image < scene->image_count && (s.keep_all_slots || slot == MODEL_SLOT_BASE)) wanted[image] = 1;
        }
    for (i = 0; i < scene->image_count; i++)
        if (wanted[i] && convert_one(&scene->images[i], source_dir, out_dir, &s, &resized, report)) converted++;
    free(wanted);
    if (converted > 0) model_report_add(report, "%d pictures were saved as %s files (%d bit)", converted, rpm_texture_extension(s.platform) + 1, s.tex_bits);
    if (resized) model_report_add(report, "Pictures were resized to fit this console (largest side up to %d)", s.tex_max);
    return 1;
}
