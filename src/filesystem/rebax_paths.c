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

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>

#include "filesystem/rebax_paths.h"
#include "filesystem/rebax_fs.h"
#include "filesystem/rebax_fs_tree.h"
#include "filesystem/rebax_archive.h"

#define REBAX_PATH_MAX 1536

static char g_root_dir[REBAX_PATH_MAX];
static char g_toolchains_dir[REBAX_PATH_MAX];
static char g_sdks_dir[REBAX_PATH_MAX];
static char g_temp_dir[REBAX_PATH_MAX];
static char g_temp_export_dir[REBAX_PATH_MAX];
static char g_editor_dir[REBAX_PATH_MAX];
static char g_shipped_dir[REBAX_PATH_MAX];
static int g_paths_ready;

typedef enum { SETUP_NONE, SETUP_MOVE, SETUP_DONE, SETUP_FAILED } setup_state_t;
static volatile setup_state_t g_setup_state = SETUP_NONE;

static void strip_trailing_sep(char *path) {
    size_t n = strlen(path);
    while (n > 1 && (path[n - 1] == '/' || path[n - 1] == '\\')) path[--n] = '\0';
}

static void compute_paths(void) {
    if (g_paths_ready) return;
#if defined(_WIN32)
    const char *local = getenv("LOCALAPPDATA");
    snprintf(g_root_dir, sizeof(g_root_dir), "%s/Rebax", local ? local : ".");
#elif defined(__ANDROID__)
    const char *internal = SDL_AndroidGetInternalStoragePath();
    if (!internal) { fprintf(stderr, "[rebax] storage path is unavailable.\n"); abort(); }
    snprintf(g_root_dir, sizeof(g_root_dir), "%s/Rebax", internal);
#else
    char *pref = SDL_GetPrefPath("", "Rebax");
    if (!pref) { fprintf(stderr, "[rebax] storage path is unavailable.\n"); abort(); }
    snprintf(g_root_dir, sizeof(g_root_dir), "%s", pref);
    SDL_free(pref);
#endif
    strip_trailing_sep(g_root_dir);
    snprintf(g_toolchains_dir, sizeof(g_toolchains_dir), "%s/toolchains", g_root_dir);
    snprintf(g_sdks_dir, sizeof(g_sdks_dir), "%s/sdks", g_root_dir);
    snprintf(g_temp_dir, sizeof(g_temp_dir), "%s/Temp", g_root_dir);
    snprintf(g_temp_export_dir, sizeof(g_temp_export_dir), "%s/export", g_temp_dir);
    snprintf(g_editor_dir, sizeof(g_editor_dir), "%s/Editor", g_root_dir);

    g_shipped_dir[0] = '\0';
#if !defined(__ANDROID__)
    char *base = SDL_GetBasePath();
    if (base) {
        snprintf(g_shipped_dir, sizeof(g_shipped_dir), "%s", base);
        SDL_free(base);
        strip_trailing_sep(g_shipped_dir);
    }
#endif

    rebax_fs_mkdir_p(g_toolchains_dir);
    rebax_fs_mkdir_p(g_sdks_dir);
    rebax_fs_remove_recursive(g_temp_export_dir);
    rebax_fs_mkdir_p(g_temp_export_dir);
    rebax_fs_mkdir_p(g_editor_dir);
    g_paths_ready = 1;
}

const char *rebax_root_dir(void) { compute_paths(); return g_root_dir; }
const char *rebax_toolchains_dir(void) { compute_paths(); return g_toolchains_dir; }
const char *rebax_toolchain_dir(void) { compute_paths(); return g_toolchains_dir; }
const char *rebax_sdks_dir(void) { compute_paths(); return g_sdks_dir; }
const char *rebax_temp_dir(void) { compute_paths(); return g_temp_dir; }
const char *rebax_temp_export_dir(void) { compute_paths(); return g_temp_export_dir; }
const char *rebax_editor_dir(void) { compute_paths(); return g_editor_dir; }

const char *rebax_logs_dir(void) {
    static char dir[1100];
    compute_paths();
#if defined(__ANDROID__)
    snprintf(dir, sizeof(dir), "%s", "/storage/emulated/0/Rebax_logs");
#else
    snprintf(dir, sizeof(dir), "%s/logs", g_root_dir);
#endif
    return dir;
}

#if !defined(__ANDROID__)
static int shipped_path(const char *name, char *out, size_t cap) {
    if (g_shipped_dir[0] == '\0') return 0;
    snprintf(out, cap, "%s/%s", g_shipped_dir, name);
    return rebax_fs_is_dir(out);
}
#endif

int rebax_paths_is_setup_needed(void) {
#if defined(__ANDROID__)
    return 0;
#else
    char path[REBAX_PATH_MAX];
    compute_paths();
    return shipped_path("sdks", path, sizeof(path)) || shipped_path("toolchains", path, sizeof(path));
#endif
}

void rebax_paths_setup_start(void) {
    compute_paths();
    if (!rebax_paths_is_setup_needed()) { g_setup_state = SETUP_DONE; return; }
    printf("[rebax] first run - moving the shipped sdks and toolchains to the Rebax folder...\n");
    g_setup_state = SETUP_MOVE;
}

#if !defined(__ANDROID__)
static void move_shipped(const char *name, const char *dst) {
    char src[REBAX_PATH_MAX];
    if (!shipped_path(name, src, sizeof(src))) return;
    if (!rebax_fs_merge_move(src, dst)) {
        fprintf(stderr, "[rebax] FAILED: could not move '%s' to '%s'.\n", src, dst);
        g_setup_state = SETUP_FAILED;
    }
}
#endif

void rebax_paths_setup_update(void) {
    if (g_setup_state != SETUP_MOVE) return;
#if defined(__ANDROID__)
    g_setup_state = SETUP_DONE;
#else
    move_shipped("sdks", g_sdks_dir);
    if (g_setup_state == SETUP_FAILED) return;
    move_shipped("toolchains", g_toolchains_dir);
    if (g_setup_state == SETUP_FAILED) return;
    g_setup_state = SETUP_DONE;
#endif
}

int rebax_paths_setup_done(void) { return g_setup_state == SETUP_DONE || g_setup_state == SETUP_FAILED || g_setup_state == SETUP_NONE; }
int rebax_paths_setup_failed(void) { return g_setup_state == SETUP_FAILED; }
