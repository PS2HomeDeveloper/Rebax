/*
 *  ____  _____ ____    _    __  __
 * |  _ \| ____| __ )  / \   \ \/ /
 * | |_) | _| | _ \ / _ \   \  /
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

#include "run/compiled/compiled_runner.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <SDL.h>

#include "editor/core/output_log.h"
#include "exporters/ps2/ps2_exporter.h"
#include "exporters/modern/modern_exporter.h"
#include "filesystem/rebax_fs.h"
#include "filesystem/storage_paths.h"
#include "packages/package_manager.h"
#include "core/engine_settings.h"
#include "project/current_project.h"
#include "run/compiled/android_embed.h"
#include "run/compiled/android_launch.h"
#include "run/compiled/game_window.h"
#include "run/compiled/game_process.h"

#if !defined(_WIN32)
#include <sys/stat.h>
#endif

#define RUN_PATH_CAP 1100

typedef enum { RUN_IDLE, RUN_BUILDING, RUN_STARTED, RUN_ENDED } run_state_t;

static run_state_t g_state = RUN_IDLE;
static char g_error[300];
static char g_status[120];
static char g_platform[24];
static char g_arch[32];
static char g_output_dir[RUN_PATH_CAP];
static char g_run_dir[RUN_PATH_CAP];
static int g_android;
static int g_embed_allowed;
static int g_embedded;
static int g_embed_done;
static int g_embed_code;
static int g_fallback_noted;
static int g_serial;
static char g_last_library[RUN_PATH_CAP];

static void run_log(const char *text) {
    char dir[1024];
    char path[1200];
    FILE *file;
    snprintf(dir, sizeof(dir), "%s", rebax_logs_dir());
    rebax_fs_mkdir_p(dir);
    snprintf(path, sizeof(path), "%s/run.log", dir);
    file = fopen(path, "a");
    if (file == NULL) return;
    fprintf(file, "%u  %s\n", (unsigned)SDL_GetTicks(), text);
    fclose(file);
}

static void finish(const char *message) {
    g_state = RUN_ENDED;
    snprintf(g_error, sizeof(g_error), "%s", message);
}

static char *g_build_log;
static size_t g_build_log_len;
static size_t g_build_log_cap;

static void build_log_reset(void) {
    g_build_log_len = 0;
    if (g_build_log != NULL) g_build_log[0] = '\0';
}

static void build_log_add(const char *line) {
    size_t length = strlen(line);
    if (g_build_log_len + length + 2 > g_build_log_cap) {
        size_t cap = g_build_log_cap == 0 ? 8192 : g_build_log_cap * 2;
        while (cap < g_build_log_len + length + 2) cap *= 2;
        if (cap > 4u * 1024u * 1024u) return;
        char *grown = (char *)realloc(g_build_log, cap);
        if (grown == NULL) return;
        g_build_log = grown;
        g_build_log_cap = cap;
    }
    memcpy(g_build_log + g_build_log_len, line, length);
    g_build_log_len += length;
    g_build_log[g_build_log_len++] = '\n';
    g_build_log[g_build_log_len] = '\0';
}

static void drain_build_log(void) {
    const char *line;
    while ((line = ps2_export_poll_next_line()) != NULL) build_log_add(line);
}

static void show_build_log(void) {
    if (g_build_log == NULL) return;
    char *cursor = g_build_log;
    while (*cursor != '\0') {
        char *end = strchr(cursor, '\n');
        if (end != NULL) *end = '\0';
        output_log_push(cursor);
        if (end == NULL) break;
        cursor = end + 1;
    }
    build_log_reset();
}

static int split_host(void) {
    const char *host = package_host_text();
    const char *dash = host != NULL ? strchr(host, '-') : NULL;
    if (dash == NULL || dash == host) return 0;
    snprintf(g_platform, sizeof(g_platform), "%.*s", (int)(dash - host), host);
    snprintf(g_arch, sizeof(g_arch), "%s", dash + 1);
    return g_arch[0] != '\0';
}

static int begin_launch(void) {
    const char *binary = modern_export_run_binary();
    char message[300];
    if (binary == NULL || binary[0] == '\0') {
        output_log_error("The build finished but no game was produced.");
        finish("Run failed. See Output");
        return 0;
    }
    if (g_android) {
        char library[RUN_PATH_CAP];
        if (g_last_library[0] != '\0') remove(g_last_library);
        snprintf(library, sizeof(library), "%s/libgame_%u_%d.so", g_run_dir, (unsigned)time(NULL), ++g_serial);
        remove(library);
        if (!rebax_fs_copy_file(binary, library)) {
            snprintf(message, sizeof(message), "copy failed: %s -> %s", binary, library);
            run_log(message);
            output_log_error("Could not copy the game library to the device storage.");
            finish("Run failed. See Output");
            return 0;
        }
        snprintf(g_last_library, sizeof(g_last_library), "%s", library);
#if !defined(_WIN32)
        chmod(library, 0444);
#endif
        const project_settings_t *settings = current_project_get_settings();
        message[0] = '\0';
        if (g_embed_allowed) {
            if (android_embed_start(library, g_run_dir, message, sizeof(message))) {
                run_log("run: started inside the editor");
                game_window_open(settings->display_width, settings->display_height);
                g_embed_done = 0;
                g_embed_code = 0;
                g_embedded = 1;
                g_state = RUN_STARTED;
                snprintf(g_status, sizeof(g_status), "Running...");
                return 1;
            }
            if (message[0] != '\0') {
                run_log(message);
                output_log_push(message);
                output_log_push("The game opens in its own window instead.");
            }
            message[0] = '\0';
        } else if (engine_settings_run_inside_editor() && !g_fallback_noted) {
            g_fallback_noted = 1;
            output_log_push("The game opens in its own window because the in-editor window stopped the editor before.");
        }
        if (!android_game_launch(library, settings->display_width >= settings->display_height, message, sizeof(message))) {
            output_log_error(message);
            finish("Run failed. See Output");
            return 0;
        }
        g_state = RUN_STARTED;
        snprintf(g_status, sizeof(g_status), "Running...");
        return 1;
    }
    char folder[RUN_PATH_CAP];
    snprintf(folder, sizeof(folder), "%s", binary);
    char *slash = strrchr(folder, '/');
    if (slash == NULL) slash = strrchr(folder, '\\');
    if (slash != NULL) *slash = '\0';
    message[0] = '\0';
    if (!game_process_start(binary, folder, message, sizeof(message))) {
        output_log_error(message);
        finish("Run failed. See Output");
        return 0;
    }
    g_state = RUN_STARTED;
    snprintf(g_status, sizeof(g_status), "Running...");
    return 1;
}

int compiled_runner_start(void) {
    g_error[0] = '\0';
    if (!package_host_supported() || !split_host()) {
        snprintf(g_error, sizeof(g_error), "Running is not available on this device");
        return 0;
    }
    g_android = android_game_supported();
    if (!g_android && !game_process_supported()) {
        snprintf(g_error, sizeof(g_error), "Running is not available on this device");
        return 0;
    }
    char log_path[RUN_PATH_CAP] = "";
    char message[300];
    message[0] = '\0';
    if (g_android) {
        if (!android_game_prepare(g_run_dir, sizeof(g_run_dir), message, sizeof(message))) {
            snprintf(g_error, sizeof(g_error), "%s", message);
            return 0;
        }
        snprintf(log_path, sizeof(log_path), "%s/output.log", g_run_dir);
        g_embed_allowed = android_embed_available(g_run_dir) && engine_settings_run_inside_editor();
        {
            char note[160];
            snprintf(note, sizeof(note), "run: inside_setting=%d embed_allowed=%d", engine_settings_run_inside_editor(), g_embed_allowed);
            run_log(note);
        }
    }
    snprintf(g_output_dir, sizeof(g_output_dir), "%s/run", rebax_temp_export_dir());
    rebax_fs_remove_recursive(g_output_dir);
    rebax_fs_mkdir_p(g_output_dir);
    output_log_clear();
    build_log_reset();
    modern_export_start_run(g_output_dir, g_platform, g_arch, log_path);
    drain_build_log();
    if (modern_export_get_status() == MODERN_EXPORT_FAILED) {
        show_build_log();
        output_log_error("The build failed.");
        snprintf(g_error, sizeof(g_error), "Build failed. See Output");
        return 0;
    }
    g_state = RUN_BUILDING;
    snprintf(g_status, sizeof(g_status), "Building...");
    return 1;
}

void compiled_runner_update(void) {
    char line[1100];
    if (g_state == RUN_BUILDING) {
        modern_export_update();
        drain_build_log();
        modern_export_status_t status = modern_export_get_status();
        if (status == MODERN_EXPORT_FAILED) {
            show_build_log();
            output_log_error("The build failed.");
            finish("Build failed. See Output");
        } else if (status == MODERN_EXPORT_SUCCESS) {
            build_log_reset();
            begin_launch();
        }
        return;
    }
    if (g_state != RUN_STARTED) return;
    if (g_embedded) {
        if (game_window_restart_requested() || game_window_close_requested()) {
            int restart = game_window_restart_requested();
            if (!g_embed_done) android_embed_stop();
            game_window_close();
            g_embedded = 0;
            while (android_game_read_line(line, sizeof(line))) output_log_push(line);
            if (restart) {
                begin_launch();
            } else if (g_embed_code != 0) {
                finish("The game stopped with an error. See Output");
            } else {
                finish("The game closed");
            }
            return;
        }
        if (!g_embed_done && android_embed_finished(&g_embed_code)) {
            android_embed_stop();
            g_embed_done = 1;
            game_window_set_finished(1);
            while (android_game_read_line(line, sizeof(line))) output_log_push(line);
            if (g_embed_code != 0) {
                snprintf(line, sizeof(line), "The game stopped with an error (code %d).", g_embed_code);
                output_log_error(line);
            }
            snprintf(g_status, sizeof(g_status), "The game finished");
        } else if (!g_embed_done) {
            while (android_game_read_line(line, sizeof(line))) output_log_push(line);
        }
        return;
    }
    if (g_android) {
        while (android_game_read_line(line, sizeof(line))) output_log_push(line);
        android_game_state_t state = android_game_state();
        if (state == ANDROID_GAME_ENDED) {
            while (android_game_read_line(line, sizeof(line))) output_log_push(line);
            finish("The game closed");
        } else if (state == ANDROID_GAME_FAILED) {
            output_log_error("The game window did not open. Update the Android SDK package and rebuild the editor.");
            finish("Run failed. See Output");
        }
        return;
    }
    while (game_process_read_line(line, sizeof(line))) output_log_push(line);
    int code = 0;
    if (!game_process_alive(&code)) {
        while (game_process_read_line(line, sizeof(line))) output_log_push(line);
        game_process_kill();
        if (code == 0) {
            finish("The game closed");
        } else {
            snprintf(line, sizeof(line), "The game stopped with an error (code %d).", code);
            output_log_error(line);
            finish("The game stopped with an error. See Output");
        }
    }
}

void compiled_runner_stop(void) {
    if (g_state == RUN_BUILDING) {
        modern_export_cancel();
        drain_build_log();
        build_log_reset();
    } else if (g_state == RUN_STARTED) {
        if (g_embedded) {
            android_embed_stop();
            game_window_close();
            g_embedded = 0;
        } else if (g_android) android_game_kill();
        else game_process_kill();
    }
    g_state = RUN_IDLE;
    g_error[0] = '\0';
}

int compiled_runner_is_running(void) { return g_state == RUN_BUILDING || g_state == RUN_STARTED; }
int compiled_runner_is_building(void) { return g_state == RUN_BUILDING; }
const char *compiled_runner_error(void) { return g_error; }
const char *compiled_runner_status(void) { return g_status; }
