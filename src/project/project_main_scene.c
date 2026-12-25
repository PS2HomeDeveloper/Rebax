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
#include <string.h>

#include "filesystem/path_utils.h"
#include "filesystem/rebax_fs.h"
#include "project/current_project.h"
#include "project/project_main_scene.h"

typedef struct {
    char (*names)[PROJECT_SCENE_NAME_MAX];
    int max;
    int count;
} list_context_t;

static int scene_name_from_path(const char *path, char *out, int cap) {
    const char *name = path;
    size_t length;
    for (const char *p = path; *p != '\0'; p++)
        if (*p == '/' || *p == '\\') name = p + 1;
    length = strlen(name);
    if (length <= 7 || strcmp(name + length - 7, ".rscene") != 0) return 0;
    length -= 7;
    if (length >= (size_t)cap) length = (size_t)cap - 1;
    memcpy(out, name, length);
    out[length] = '\0';
    return 1;
}

static void on_file(const char *path, void *user) {
    list_context_t *ctx = (list_context_t *)user;
    char name[PROJECT_SCENE_NAME_MAX];
    if (ctx->count >= ctx->max || !scene_name_from_path(path, name, sizeof(name))) return;
    for (int i = 0; i < ctx->count; i++)
        if (strcmp(ctx->names[i], name) == 0) return;
    snprintf(ctx->names[ctx->count++], PROJECT_SCENE_NAME_MAX, "%s", name);
}

int project_main_scene_list(char names[][PROJECT_SCENE_NAME_MAX], int max) {
    list_context_t ctx = { names, max, 0 };
    const char *root = current_project_get_path();
    if (root == NULL) return 0;
    rebax_fs_walk_files(root, on_file, &ctx);
    for (int i = 1; i < ctx.count; i++) {
        char key[PROJECT_SCENE_NAME_MAX];
        int j = i - 1;
        snprintf(key, sizeof(key), "%s", names[i]);
        while (j >= 0 && strcmp(names[j], key) > 0) {
            snprintf(names[j + 1], PROJECT_SCENE_NAME_MAX, "%s", names[j]);
            j--;
        }
        snprintf(names[j + 1], PROJECT_SCENE_NAME_MAX, "%s", key);
    }
    return ctx.count;
}

void project_main_scene_effective(char *out, int cap) {
    char names[PROJECT_MAIN_SCENE_LIST_MAX][PROJECT_SCENE_NAME_MAX];
    const project_settings_t *settings = current_project_get_settings();
    int count = project_main_scene_list(names, PROJECT_MAIN_SCENE_LIST_MAX);
    out[0] = '\0';
    if (count == 0) return;
    if (settings != NULL && settings->main_scene[0] != '\0')
        for (int i = 0; i < count; i++)
            if (strcmp(names[i], settings->main_scene) == 0) { snprintf(out, (size_t)cap, "%s", names[i]); return; }
    for (int i = 0; i < count; i++)
        if (strcmp(names[i], "main") == 0) { snprintf(out, (size_t)cap, "main"); return; }
    snprintf(out, (size_t)cap, "%s", names[0]);
}

int project_main_scene_set(const char *name) {
    const project_settings_t *old = current_project_get_settings();
    const char *root = current_project_get_path();
    project_settings_t updated;
    if (old == NULL || root == NULL || name == NULL) return 0;
    updated = *old;
    snprintf(updated.main_scene, sizeof(updated.main_scene), "%s", name);
    if (!project_file_save(root, &updated)) return 0;
    current_project_set(root, &updated);
    return 1;
}

void project_main_scene_renamed(const char *old_path, const char *new_path) {
    const project_settings_t *settings = current_project_get_settings();
    char old_name[PROJECT_SCENE_NAME_MAX], new_name[PROJECT_SCENE_NAME_MAX];
    if (settings == NULL || !scene_name_from_path(old_path, old_name, sizeof(old_name))) return;
    if (strcmp(settings->main_scene, old_name) != 0) return;
    if (scene_name_from_path(new_path, new_name, sizeof(new_name))) project_main_scene_set(new_name);
    else project_main_scene_set("");
}

void project_main_scene_removed(const char *path) {
    const project_settings_t *settings = current_project_get_settings();
    char name[PROJECT_SCENE_NAME_MAX];
    if (settings == NULL || !scene_name_from_path(path, name, sizeof(name))) return;
    if (strcmp(settings->main_scene, name) == 0) project_main_scene_set("");
}
