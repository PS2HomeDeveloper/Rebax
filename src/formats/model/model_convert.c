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
#include <strings.h>

#include "filesystem/path_utils.h"
#include "filesystem/rebax_fs.h"
#include "formats/model/model_convert.h"
#include "formats/model/model_io.h"
#include "formats/model/model_read.h"
#include "formats/model/model_write.h"
#include "formats/model/rpm/rpm_textures.h"

typedef struct {
    const char *name;
    const char *extension;
} format_t;

static const format_t g_formats[] = {
    { "OBJ", ".obj" },
    { "GLB", ".glb" },
    { "FBX", ".fbx" },
    { "PS1", ".rp1m" },
    { "PS2", ".rp2m" },
};

int model_convert_format_count(void) { return (int)(sizeof(g_formats) / sizeof(g_formats[0])); }

const char *model_convert_format_name(int format) { return format >= 0 && format < model_convert_format_count() ? g_formats[format].name : ""; }

const char *model_convert_format_extension(int format) { return format >= 0 && format < model_convert_format_count() ? g_formats[format].extension : ""; }

int model_convert_format_of(const char *path) {
    const char *dot = path != NULL ? strrchr(path, '.') : NULL;
    int i;
    if (dot == NULL) return -1;
    if (strcasecmp(dot, ".gltf") == 0) return 1;
    for (i = 0; i < model_convert_format_count(); i++)
        if (strcasecmp(dot, g_formats[i].extension) == 0) return i;
    return -1;
}

int model_convert_platform(int format) {
    return format == 3 ? RPM_PLATFORM_PS1 : (format == 4 ? RPM_PLATFORM_PS2 : 0);
}

int model_convert_inspect(const char *source, rpm_info_t *info) {
    model_report_t ignored;
    model_scene_t *scene;
    memset(&ignored, 0, sizeof(ignored));
    memset(info, 0, sizeof(*info));
    scene = model_read(source, &ignored);
    if (scene == NULL) return 0;
    rpm_inspect(scene, info);
    model_scene_free(scene);
    return 1;
}

void model_convert_options_default(int target, model_convert_options_t *options) {
    options->extract_images = 1;
    rpm_choice_default(model_convert_platform(target), &options->choice);
}

static void unique_path(const char *directory, const char *stem, const char *extension, char *out, int size) {
    char name[MODEL_PATH_MAX];
    int n;
    snprintf(name, sizeof(name), "%s%s", stem, extension);
    path_utils_join(out, size, directory, name);
    for (n = 1; rebax_fs_exists(out) && n < 1000; n++) {
        snprintf(name, sizeof(name), "%s_%d%s", stem, n, extension);
        path_utils_join(out, size, directory, name);
    }
}

static int same_file_exists(const char *directory, const char *stem, const char *extension, const model_image_t *image, char *path, int size) {
    size_t length = 0;
    unsigned char *existing;
    int same;
    {
        char name[MODEL_PATH_MAX];
        int n;
        for (n = 0; n < 1000; n++) {
            if (n == 0) snprintf(name, sizeof(name), "%s%s", stem, extension);
            else snprintf(name, sizeof(name), "%s_%d%s", stem, n, extension);
            path_utils_join(path, size, directory, name);
            if (!rebax_fs_exists(path)) return 0;
            existing = model_io_read(path, &length);
            same = existing != NULL && length == image->size && memcmp(existing, image->data, length) == 0;
            free(existing);
            if (same) return 1;
        }
    }
    return 0;
}

static void extract_images(model_scene_t *scene, const char *directory, model_report_t *report) {
    int i;
    for (i = 0; i < scene->image_count; i++) {
        model_image_t *image = &scene->images[i];
        char stem[MODEL_NAME_MAX], extension[16], path[MODEL_PATH_MAX], file[MODEL_NAME_MAX];
        const char *dot;
        if (image->data == NULL || image->size == 0) continue;
        snprintf(stem, sizeof(stem), "%s", image->name);
        extension[0] = '\0';
        dot = strrchr(stem, '.');
        if (dot != NULL) {
            snprintf(extension, sizeof(extension), "%s", dot);
            stem[dot - stem] = '\0';
        }
        if (!same_file_exists(directory, stem, extension, image, path, sizeof(path)))
            unique_path(directory, stem, extension, path, sizeof(path));
        else {
            path_utils_basename_copy(path, file, sizeof(file));
            snprintf(image->name, sizeof(image->name), "%s", file);
            snprintf(image->path, sizeof(image->path), "%s", file);
            free(image->data);
            image->data = NULL;
            image->size = 0;
            continue;
        }
        if (!rebax_fs_write_atomic(path, image->data, image->size)) {
            model_report_add(report, "Image '%s' could not be saved", image->name);
            continue;
        }
        path_utils_basename_copy(path, file, sizeof(file));
        snprintf(image->name, sizeof(image->name), "%s", file);
        snprintf(image->path, sizeof(image->path), "%s", file);
        free(image->data);
        image->data = NULL;
        image->size = 0;
    }
}

int model_convert_run(const char *source, int target, const model_convert_options_t *options, char *out_path, int out_size, model_report_t *report) {
    model_scene_t *scene;
    char directory[MODEL_PATH_MAX], stem[MODEL_NAME_MAX];
    int ok, platform;
    if (target < 0 || target >= model_convert_format_count()) return 0;
    scene = model_read(source, report);
    if (scene == NULL) {
        model_report_add(report, "The model could not be read");
        return 0;
    }
    platform = model_convert_platform(target);
    path_utils_parent(source, directory, sizeof(directory));
    path_utils_basename_no_ext(source, stem, sizeof(stem));
    unique_path(directory, stem, g_formats[target].extension, out_path, out_size);
    if (platform != 0) {
        rpm_choice_t choice = options->choice;
        choice.platform = platform;
        rpm_textures_convert(scene, directory, directory, &choice, report);
        ok = rpm_write(scene, out_path, &choice, report);
    } else {
        if (options->extract_images || target == 0) extract_images(scene, directory, report);
        ok = model_write(scene, out_path, report);
    }
    if (!ok) model_report_add(report, "The converted file could not be saved");
    model_scene_free(scene);
    return ok;
}
