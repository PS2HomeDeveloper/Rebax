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

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "filesystem/path_utils.h"

int path_utils_compare_names(const void *a, const void *b) {
    return strcmp(*(const char * const *)a, *(const char * const *)b);
}

int path_utils_compare_names_ci(const void *a, const void *b) {
    const unsigned char *left = (const unsigned char *)*(const char * const *)a;
    const unsigned char *right = (const unsigned char *)*(const char * const *)b;
    while (*left != '\0' && *right != '\0') {
        int diff = tolower(*left) - tolower(*right);
        if (diff != 0) return diff;
        left++; right++;
    }
    return tolower(*left) - tolower(*right);
}

const char *path_utils_basename(const char *path) {
    if (path == NULL) return "";
    const char *slash = strrchr(path, '/');
    const char *back = strrchr(path, '\\');
    if (back != NULL && (slash == NULL || back > slash)) slash = back;
    return (slash != NULL) ? slash + 1 : path;
}

void path_utils_basename_copy(const char *path, char *out, int out_size) {
    if (path == NULL || out == NULL || out_size <= 0) return;
    strncpy(out, path_utils_basename(path), (size_t)out_size - 1);
    out[out_size - 1] = '\0';
}

void path_utils_basename_no_ext(const char *path, char *out, int out_size) {
    path_utils_basename_copy(path, out, out_size);
    char *dot = strrchr(out, '.');
    if (dot != NULL) *dot = '\0';
}

const char *path_utils_extension(const char *path) {
    if (path == NULL) return NULL;
    const char *name = path_utils_basename(path);
    const char *dot = strrchr(name, '.');
    if (dot == NULL || dot[1] == '\0') return NULL;
    return dot + 1;
}

int path_utils_has_suffix(const char *path, const char *suffix) {
    size_t path_len = strlen(path);
    size_t suffix_len = strlen(suffix);
    return suffix_len <= path_len && strcmp(path + path_len - suffix_len, suffix) == 0;
}

int path_utils_has_suffix_ci(const char *path, const char *suffix) {
    size_t path_len = strlen(path);
    size_t suffix_len = strlen(suffix);
    if (suffix_len > path_len) return 0;
    const unsigned char *a = (const unsigned char *)path + path_len - suffix_len;
    const unsigned char *b = (const unsigned char *)suffix;
    for (; *b != '\0'; a++, b++) {
        if (tolower(*a) != tolower(*b)) return 0;
    }
    return 1;
}

static int has_drive_prefix(const char *path) {
#if defined(_WIN32)
    return path != NULL && isalpha((unsigned char)path[0]) && path[1] == ':';
#else
    (void)path;
    return 0;
#endif
}

int path_utils_is_absolute(const char *path) {
    if (path == NULL || path[0] == '\0') return 0;
    if (path[0] == '/' || path[0] == '\\') return 1;
    return has_drive_prefix(path) && (path[2] == '/' || path[2] == '\\' || path[2] == '\0');
}

int path_utils_is_drive_root(const char *path) {
    return has_drive_prefix(path) && (path[2] == '\0' || ((path[2] == '/' || path[2] == '\\') && path[3] == '\0'));
}

void path_utils_normalize(char *path) {
    size_t read = 0, write = 0, len;
    if (path == NULL) return;
    len = strlen(path);
    while (read < len) {
        char c = path[read++];
        if (c == '\\') c = '/';
        if (c == '/' && write > 0 && path[write - 1] == '/') continue;
        path[write++] = c;
    }
    path[write] = '\0';
    if (has_drive_prefix(path) && path[2] == '\0') { path[2] = '/'; path[3] = '\0'; write = 3; }
    while (write > 1 && path[write - 1] == '/' && !(has_drive_prefix(path) && write == 3)) path[--write] = '\0';
}

int path_utils_join(char *out, int size, const char *dir, const char *name) {
    int n;
    if (out == NULL || size <= 0) return 0;
    if (dir == NULL || dir[0] == '\0') n = snprintf(out, (size_t)size, "%s", name != NULL ? name : "");
    else {
        size_t dl = strlen(dir);
        int ends = dir[dl - 1] == '/' || dir[dl - 1] == '\\';
        while (name != NULL && (*name == '/' || *name == '\\')) name++;
        n = snprintf(out, (size_t)size, "%s%s%s", dir, ends ? "" : "/", name != NULL ? name : "");
    }
    return n >= 0 && n < size;
}

int path_utils_parent(const char *path, char *out, int size) {
    char *slash;
    if (path == NULL || out == NULL || size <= 0) return 0;
    snprintf(out, (size_t)size, "%s", path);
    path_utils_normalize(out);
    if (strcmp(out, "/") == 0 || path_utils_is_drive_root(out)) return 0;
    slash = strrchr(out, '/');
    if (slash == NULL) return 0;
    if (slash == out) out[1] = '\0';
    else if (has_drive_prefix(out) && slash == out + 2) out[3] = '\0';
    else *slash = '\0';
    return 1;
}
