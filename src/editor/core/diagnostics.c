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
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include "editor/core/diagnostics.h"
#include "exporters/common/export_native.h"
#include "exporters/modern/modern_exporter.h"
#include "filesystem/rebax_fs.h"
#include "filesystem/rebax_paths.h"
#include "platform/common/window.h"
#include "project/current_project.h"
#include "project/project_file.h"
#include "scene/scene_data.h"

#define DIAGNOSTICS_MAX 200
#define DIAGNOSTICS_DELAY_MS 1000
#define DIAGNOSTICS_OUTPUT_MAX 65536

static diagnostic_t g_items[DIAGNOSTICS_MAX];
static int g_count = 0;
static int g_errors = 0, g_warnings = 0;
static diagnostics_state_t g_state = DIAGNOSTICS_IDLE;

static char g_pending_path[1024], g_pending_title[128];
static char *g_pending_text = NULL;
static size_t g_pending_length = 0;
static int g_pending = 0;
static unsigned g_pending_tick = 0;

static char g_result_title[128];
static char g_job_title[128];
static char g_job_relative[1024];
static char g_job_temp[1600];
static FILE *g_pipe = NULL;
static int g_fd = -1;
static char *g_output = NULL;
static size_t g_output_length = 0;

static void copy_pending(const char *path, const char *title, const char *text, size_t length) {
    char *copy = (char *)realloc(g_pending_text, length + 1);
    if (copy == NULL) return;
    memcpy(copy, text, length);
    copy[length] = '\0';
    g_pending_text = copy;
    g_pending_length = length;
    snprintf(g_pending_path, sizeof(g_pending_path), "%s", path != NULL ? path : "");
    snprintf(g_pending_title, sizeof(g_pending_title), "%s", title != NULL ? title : "untitled.c");
}

void diagnostics_submit(const char *file_path, const char *title, const char *text, size_t length) {
    if (text == NULL) return;
    copy_pending(file_path, title, text, length);
    g_pending = 1;
    g_pending_tick = window_ticks();
}

void diagnostics_check_now(void) {
    if (g_pending) g_pending_tick = window_ticks() - DIAGNOSTICS_DELAY_MS;
}

void diagnostics_clear(void) {
    g_count = g_errors = g_warnings = 0;
    g_result_title[0] = '\0';
    g_pending = 0;
    g_state = DIAGNOSTICS_IDLE;
}

int diagnostics_count(void) { return g_count; }
const diagnostic_t *diagnostics_get(int index) { return index >= 0 && index < g_count ? &g_items[index] : NULL; }
int diagnostics_error_count(void) { return g_errors; }
int diagnostics_warning_count(void) { return g_warnings; }
const char *diagnostics_title(void) { return g_result_title; }
diagnostics_state_t diagnostics_state(void) { return g_state; }

static void relative_to_project(const char *path, const char *title, char *out, size_t cap) {
    const char *root = current_project_get_path();
    size_t root_length = root != NULL ? strlen(root) : 0;
    if (path[0] != '\0' && root_length > 0 && strncmp(path, root, root_length) == 0 && (path[root_length] == '/' || path[root_length] == '\\'))
        snprintf(out, cap, "%s", path + root_length + 1);
    else
        snprintf(out, cap, "source/%s", title);
    for (char *c = out; *c != '\0'; c++) if (*c == '\\') *c = '/';
}

static void copy_walk_file(const char *file_path, void *user_data) {
    const char *source_root = (const char *)((void **)user_data)[0];
    const char *destination_root = (const char *)((void **)user_data)[1];
    char destination[1800], parent[1800];
    size_t root_length = strlen(source_root);
    if (strncmp(file_path, source_root, root_length) != 0) return;
    const char *relative = file_path + root_length;
    while (*relative == '/' || *relative == '\\') relative++;
    snprintf(destination, sizeof(destination), "%s/%s", destination_root, relative);
    snprintf(parent, sizeof(parent), "%s", destination);
    char *slash = strrchr(parent, '/');
    if (slash != NULL) { *slash = '\0'; rebax_fs_mkdir_p(parent); }
    rebax_fs_copy_file(file_path, destination);
}

static void set_unavailable(void) {
    g_count = g_errors = g_warnings = 0;
    g_state = DIAGNOSTICS_UNAVAILABLE;
}

static int start_job(void) {
    const project_settings_t *settings = current_project_get_settings();
    const char *root = current_project_get_path();
    char work[1500], source_copy[1800], command[32768], message[64], extension_check[16];
    if (settings == NULL || root == NULL || settings->type != PROJECT_TYPE_MODERN) { set_unavailable(); return 0; }
    snprintf(work, sizeof(work), "%s/diagnostics", rebax_temp_export_dir());
    relative_to_project(g_pending_path, g_pending_title, g_job_relative, sizeof(g_job_relative));
    {
        const char *dot = strrchr(g_job_relative, '.');
        snprintf(extension_check, sizeof(extension_check), "%s", dot != NULL ? dot : "");
        if (strcmp(extension_check, ".c") != 0 && strcmp(extension_check, ".cpp") != 0 && strcmp(extension_check, ".cc") != 0 && strcmp(extension_check, ".cxx") != 0 &&
            strcmp(extension_check, ".h") != 0 && strcmp(extension_check, ".hpp") != 0) {
            g_count = g_errors = g_warnings = 0;
            g_state = DIAGNOSTICS_IDLE;
            return 0;
        }
    }
    {
        char project_dir[1700], source_dir[1700];
        void *context[2];
        snprintf(project_dir, sizeof(project_dir), "%s/src/project", work);
        rebax_fs_remove_recursive(project_dir);
        rebax_fs_mkdir_p(project_dir);
        snprintf(source_dir, sizeof(source_dir), "%s/source", root);
        snprintf(source_copy, sizeof(source_copy), "%s/source", project_dir);
        context[0] = source_dir;
        context[1] = source_copy;
        if (rebax_fs_is_dir(source_dir)) rebax_fs_walk_files(source_dir, copy_walk_file, context);
    }
    snprintf(g_job_temp, sizeof(g_job_temp), "%s/src/project/%s", work, g_job_relative);
    {
        char parent[1700];
        snprintf(parent, sizeof(parent), "%s", g_job_temp);
        char *slash = strrchr(parent, '/');
        if (slash != NULL) { *slash = '\0'; rebax_fs_mkdir_p(parent); }
    }
    if (!rebax_fs_write_atomic(g_job_temp, g_pending_text != NULL ? g_pending_text : "", g_pending_length)) { set_unavailable(); return 0; }
    message[0] = '\0';
    if (!modern_diagnostics_prepare(work, g_job_relative, settings->display_width, settings->display_height, command, sizeof(command), message, sizeof(message))) {
        if (strcmp(message, "busy") == 0) return 0;
        set_unavailable();
        return 0;
    }
    g_pipe = popen(command, "r");
    if (g_pipe == NULL) { set_unavailable(); return 0; }
    g_fd = fileno(g_pipe);
#if !defined(_WIN32)
    fcntl(g_fd, F_SETFL, fcntl(g_fd, F_GETFL, 0) | O_NONBLOCK);
#endif
    if (g_output == NULL) g_output = (char *)malloc(DIAGNOSTICS_OUTPUT_MAX);
    g_output_length = 0;
    snprintf(g_job_title, sizeof(g_job_title), "%s", g_pending_title);
    g_pending = 0;
    g_state = DIAGNOSTICS_CHECKING;
    return 1;
}

static void add_item(const char *file, int line, int column, diagnostic_severity_t severity, const char *message) {
    if (g_count >= DIAGNOSTICS_MAX) return;
    diagnostic_t *item = &g_items[g_count++];
    snprintf(item->file, sizeof(item->file), "%s", file);
    item->line = line;
    item->column = column;
    item->severity = severity;
    snprintf(item->message, sizeof(item->message), "%s", message);
    if (severity == DIAGNOSTIC_ERROR) g_errors++; else g_warnings++;
}

static void parse_output(void) {
    char *cursor = g_output;
    g_count = g_errors = g_warnings = 0;
    while (cursor != NULL && *cursor != '\0') {
        char *end = strchr(cursor, '\n');
        if (end != NULL) *end = '\0';
        char *severity_text = strstr(cursor, ": error: ");
        diagnostic_severity_t severity = DIAGNOSTIC_ERROR;
        size_t skip = 9;
        if (severity_text == NULL) { severity_text = strstr(cursor, ": fatal error: "); skip = 15; }
        if (severity_text == NULL) { severity_text = strstr(cursor, ": warning: "); severity = DIAGNOSTIC_WARNING; skip = 11; }
        if (severity_text != NULL) {
            char *position = severity_text;
            int column = 0, line = 0;
            while (position > cursor && position[-1] >= '0' && position[-1] <= '9') position--;
            if (position > cursor && position[-1] == ':' && position != severity_text) {
                column = atoi(position);
                char *line_end = position - 1;
                char *line_start = line_end;
                while (line_start > cursor && line_start[-1] >= '0' && line_start[-1] <= '9') line_start--;
                if (line_start != line_end && line_start > cursor && line_start[-1] == ':') {
                    char file_buffer[512];
                    size_t file_length = (size_t)(line_start - 1 - cursor);
                    line = atoi(line_start);
                    if (file_length >= sizeof(file_buffer)) file_length = sizeof(file_buffer) - 1;
                    memcpy(file_buffer, cursor, file_length);
                    file_buffer[file_length] = '\0';
                    const char *base = strrchr(file_buffer, '/');
                    base = base != NULL ? base + 1 : file_buffer;
                    if (strstr(file_buffer, "/project/") != NULL) add_item(base, line, column, severity, severity_text + skip);
                }
            }
        }
        cursor = end != NULL ? end + 1 : NULL;
    }
    {
        const char *root = current_project_get_path();
        char source_dir[1100];
        if (root != NULL && root[0] != '\0') {
            snprintf(source_dir, sizeof(source_dir), "%s/source", root);
            if (rebax_fs_is_dir(source_dir)) {
                int mains = export_native_main_count(source_dir);
                if (mains > 1) add_item("source", 0, 0, DIAGNOSTIC_WARNING, "The project has more than one main function.");
            }
        }
    }
    {
        int has_3d = 0, has_camera = 0;
        for (int i = 0; i < scene_data_get_node_count(); i++) {
            if (scene_data_get_type(i) == NODE_TYPE_CAMERA_3D) has_camera = 1;
            else if (scene_data_has_transform_3d(i)) has_3d = 1;
        }
        if (has_3d && !has_camera) add_item("scene", 0, 0, DIAGNOSTIC_WARNING, "This scene has 3D nodes but no Camera3D, so a default camera is used.");
    }
    snprintf(g_result_title, sizeof(g_result_title), "%s", g_job_title);
}

void diagnostics_update(void) {
    if (g_pipe != NULL) {
        char chunk[1024];
        ssize_t n;
        while ((n = read(g_fd, chunk, sizeof(chunk))) > 0) {
            if (g_output != NULL && g_output_length + (size_t)n < DIAGNOSTICS_OUTPUT_MAX - 1) {
                memcpy(g_output + g_output_length, chunk, (size_t)n);
                g_output_length += (size_t)n;
            }
        }
        if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
            pclose(g_pipe);
            g_pipe = NULL;
            g_fd = -1;
            if (g_output != NULL) {
                g_output[g_output_length] = '\0';
                parse_output();
            }
            g_state = DIAGNOSTICS_IDLE;
        }
        return;
    }
    if (g_pending && window_ticks() - g_pending_tick >= DIAGNOSTICS_DELAY_MS) start_job();
}

#define CHECK_MAX_FILES 256
static char g_check_files[CHECK_MAX_FILES][1024];
static int g_check_file_count = 0;

static void collect_check_file(const char *file_path, void *user_data) {
    (void)user_data;
    const char *dot = strrchr(file_path, '.');
    if (dot == NULL || g_check_file_count >= CHECK_MAX_FILES) return;
    if (strcmp(dot, ".c") != 0 && strcmp(dot, ".cpp") != 0 && strcmp(dot, ".cc") != 0 && strcmp(dot, ".cxx") != 0) return;
    snprintf(g_check_files[g_check_file_count++], sizeof(g_check_files[0]), "%s", file_path);
}

int diagnostics_check_project(void) {
    const project_settings_t *settings = current_project_get_settings();
    const char *root = current_project_get_path();
    char work[1500], source_dir[1700], project_dir[1700], destination[1800], command[32768], message[64];
    int errors = 0;
    if (settings == NULL || root == NULL || settings->type != PROJECT_TYPE_MODERN) return -1;
    snprintf(work, sizeof(work), "%s/diagnostics", rebax_temp_export_dir());
    snprintf(source_dir, sizeof(source_dir), "%s/source", root);
    if (!rebax_fs_is_dir(source_dir)) return 0;
    snprintf(project_dir, sizeof(project_dir), "%s/src/project", work);
    snprintf(destination, sizeof(destination), "%s/source", project_dir);
    rebax_fs_remove_recursive(project_dir);
    rebax_fs_mkdir_p(project_dir);
    {
        void *context[2];
        context[0] = source_dir;
        context[1] = destination;
        rebax_fs_walk_files(source_dir, copy_walk_file, context);
    }
    g_check_file_count = 0;
    rebax_fs_walk_files(source_dir, collect_check_file, NULL);
    if (g_output == NULL) g_output = (char *)malloc(DIAGNOSTICS_OUTPUT_MAX);
    if (g_output == NULL) return -1;
    for (int i = 0; i < g_check_file_count; i++) {
        size_t root_length = strlen(root);
        const char *relative = g_check_files[i] + root_length;
        while (*relative == '/' || *relative == '\\') relative++;
        message[0] = '\0';
        if (!modern_diagnostics_prepare(work, relative, settings->display_width, settings->display_height, command, sizeof(command), message, sizeof(message))) return -1;
        FILE *pipe = popen(command, "r");
        if (pipe == NULL) return -1;
        g_output_length = fread(g_output, 1, DIAGNOSTICS_OUTPUT_MAX - 1, pipe);
        pclose(pipe);
        g_output[g_output_length] = '\0';
        snprintf(g_job_title, sizeof(g_job_title), "%s", relative);
        parse_output();
        for (int d = 0; d < g_count; d++) {
            fprintf(stderr, "%s:%d:%d: %s: %s\n", g_items[d].file, g_items[d].line, g_items[d].column,
                    g_items[d].severity == DIAGNOSTIC_ERROR ? "error" : "warning", g_items[d].message);
        }
        errors += g_errors;
    }
    return errors;
}

void diagnostics_shutdown(void) {
    if (g_pipe != NULL) { pclose(g_pipe); g_pipe = NULL; }
    free(g_output);
    free(g_pending_text);
    g_output = NULL;
    g_pending_text = NULL;
}
