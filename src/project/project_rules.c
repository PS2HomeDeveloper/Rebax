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

#include "project/project_rules.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "project/current_project.h"
#include "project/project_file.h"

static void scene_key(const char *file_name, char *out, size_t size) {
    const char *slash = strrchr(file_name, '/');
    const char *base = slash != NULL ? slash + 1 : file_name;
    size_t n = 0;
    for (; base[n] != '\0' && n + 1 < size; n++) {
        unsigned char c = (unsigned char)base[n];
        if (c == '.' && strcmp(base + n, ".rscene") == 0) break;
        out[n] = (isalnum(c) || c == '_') ? (char)tolower(c) : '_';
    }
    out[n] = '\0';
}

static int walk(const char *dir, const char *key, const char *except_path, int depth) {
    DIR *d = opendir(dir);
    if (d == NULL || depth > 16) { if (d != NULL) closedir(d); return 0; }
    struct dirent *e;
    int found = 0;
    while (!found && (e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        char full[1536];
        snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) { found = walk(full, key, except_path, depth + 1); continue; }
        size_t len = strlen(e->d_name);
        if (len <= 7 || strcmp(e->d_name + len - 7, ".rscene") != 0) continue;
        if (except_path != NULL && strcmp(full, except_path) == 0) continue;
        char other[256];
        scene_key(e->d_name, other, sizeof(other));
        if (strcmp(other, key) == 0) found = 1;
    }
    closedir(d);
    return found;
}

int project_scene_name_taken(const char *file_name, const char *except_path) {
    const char *root = current_project_get_path();
    char key[256], scenes[1100];
    if (root == NULL || file_name == NULL) return 0;
    scene_key(file_name, key, sizeof(key));
    snprintf(scenes, sizeof(scenes), "%s/%s", root, PROJECT_SCENES_DIR);
    return walk(scenes, key, except_path, 0);
}

int project_scene_unique_path(const char *dir, const char *file_name, char *out, size_t size) {
    char stem[128];
    const char *slash = strrchr(file_name, '/');
    snprintf(stem, sizeof(stem), "%s", slash != NULL ? slash + 1 : file_name);
    char *dot = strrchr(stem, '.');
    if (dot != NULL && strcmp(dot, ".rscene") == 0) *dot = '\0';
    char name[160];
    snprintf(out, size, "%s/%s.rscene", dir, stem);
    for (int i = 2; i < 1000; i++) {
        snprintf(name, sizeof(name), "%s.rscene", stem);
        if (!project_scene_name_taken(name, NULL)) return 1;
        snprintf(name, sizeof(name), "%.120s_%d.rscene", stem, i);
        snprintf(out, size, "%s/%s", dir, name);
        if (!project_scene_name_taken(name, NULL)) return 1;
    }
    return 0;
}
