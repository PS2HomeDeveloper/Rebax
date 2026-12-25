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

#include "project/project_file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "filesystem/config_file.h"
#include "filesystem/rebax_fs.h"

#define REBAX_STR2(x) #x
#define REBAX_STR(x) REBAX_STR2(x)
#define ENGINE_VERSION REBAX_STR(REBAX_ENGINE_VERSION)
#define FILE_MAX 8192

static int is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static void set_error(char *error, int cap, const char *text) {
    if (error != NULL && cap > 0) snprintf(error, (size_t)cap, "%s", text);
}

static void default_display(project_type_t type, int *w, int *h) {
    if (type == PROJECT_TYPE_PS1) { *w = 320; *h = 240; }
    else if (type == PROJECT_TYPE_PS2) { *w = 640; *h = 448; }
    else { *w = 1280; *h = 720; }
}

void project_settings_defaults(project_settings_t *settings, const char *name, project_type_t type, dev_system_t dev_system) {
    memset(settings, 0, sizeof(*settings));
    settings->format = PROJECT_FORMAT_VERSION;
    snprintf(settings->name, sizeof(settings->name), "%s", name != NULL ? name : "");
    snprintf(settings->game_name, sizeof(settings->game_name), "%s", name != NULL ? name : "");
    snprintf(settings->engine_version, sizeof(settings->engine_version), "%s", ENGINE_VERSION);
    settings->type = type;
    settings->dev_system = dev_system;
    settings->platforms = project_type_default_platforms(type);
    default_display(type, &settings->display_width, &settings->display_height);
    settings->autosave_seconds = 120;
}

static void safe_text(const char *in, char *out, int cap, int spaces_to_underscore) {
    int n = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p != '\0' && n < cap - 1; p++) {
        unsigned char c = *p;
        if (c < 32 || c == 127 || strchr("/\\:*?\"<>|", c) != NULL) c = '_';
        else if (spaces_to_underscore && c == ' ') c = '_';
        out[n++] = (char)c;
    }
    out[n] = '\0';
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '.')) out[--n] = '\0';
    int lead = 0;
    while (out[lead] == ' ' || out[lead] == '.') lead++;
    if (lead > 0) memmove(out, out + lead, strlen(out + lead) + 1);
    if (out[0] == '\0') snprintf(out, (size_t)cap, "%s", spaces_to_underscore ? "Game" : "Project");
}

void project_folder_from_name(const char *name, char *out, int cap) {
    safe_text(name != NULL ? name : "", out, cap, 0);
}

void project_output_name(const project_settings_t *settings, char *out, int cap) {
    const char *source = settings != NULL && settings->game_name[0] != '\0' ? settings->game_name : (settings != NULL ? settings->name : "");
    safe_text(source, out, cap, 1);
}

const char *project_name_error(const char *name) {
    if (name == NULL || name[0] == '\0') return "Enter a project name.";
    size_t len = strlen(name);
    if (len > PROJECT_NAME_MAX) return "The project name is too long.";
    if (name[0] == ' ' || name[len - 1] == ' ')
        return "The name cannot start or end with a space.";
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c < 32 || c == 127) return "The name contains a character that is not allowed.";
    }
    return NULL;
}

int project_path_assets(const char *root, char *out, int cap) {
    return snprintf(out, (size_t)cap, "%s/%s", root, PROJECT_ASSETS_DIR) < cap;
}

int project_path_meta(const char *root, char *out, int cap) {
    return snprintf(out, (size_t)cap, "%s/%s", root, PROJECT_META_DIR) < cap;
}

int project_file_save(const char *root, const project_settings_t *s) {
    char path[1100], platforms[96], text[1024];
    snprintf(path, sizeof(path), "%s/%s", root, PROJECT_FILE_NAME);
    project_platforms_format(s->platforms, platforms, sizeof(platforms));
    int n = snprintf(text, sizeof(text),
                     "project_format=%d\nname=%s\ngame_name=%s\nengine_version=%s\nproject_type=%s\ndev_system=%s\nplatforms=%s\ndisplay_width=%d\ndisplay_height=%d\nautosave_seconds=%d\nrun_mode=%s\nmain_scene=%s\n",
                     s->format, s->name, s->game_name[0] ? s->game_name : s->name, s->engine_version, project_type_id(s->type), dev_system_id(s->dev_system),
                     platforms, s->display_width, s->display_height, s->autosave_seconds, s->run_mode, s->main_scene);
    if (n < 0 || n >= (int)sizeof(text)) return 0;
    return rebax_fs_write_atomic(path, text, (size_t)n);
}

static void folder_name(const char *root, char *out, size_t cap) {
    const char *slash = strrchr(root, '/');
    const char *back = strrchr(root, '\\');
    if (back != NULL && (slash == NULL || back > slash)) slash = back;
    snprintf(out, cap, "%s", slash != NULL ? slash + 1 : root);
}

typedef struct {
    project_settings_t *settings;
    int saw_type;
    int bad;
} load_context_t;

static void on_project_line(const char *key, const char *value, void *user) {
    load_context_t *ctx = (load_context_t *)user;
    project_settings_t *s = ctx->settings;
    if (strcmp(key, "project_format") == 0) s->format = atoi(value);
    else if (strcmp(key, "name") == 0) snprintf(s->name, sizeof(s->name), "%s", value);
    else if (strcmp(key, "game_name") == 0) snprintf(s->game_name, sizeof(s->game_name), "%s", value);
    else if (strcmp(key, "engine_version") == 0) snprintf(s->engine_version, sizeof(s->engine_version), "%s", value);
    else if (strcmp(key, "project_type") == 0) { if (!project_type_parse(value, &s->type)) ctx->bad = 1; ctx->saw_type = 1; }
    else if (strcmp(key, "dev_system") == 0) { if (!dev_system_parse(value, &s->dev_system)) ctx->bad = 1; }
    else if (strcmp(key, "platforms") == 0) s->platforms = project_platforms_parse(value);
    else if (strcmp(key, "display_width") == 0) s->display_width = atoi(value);
    else if (strcmp(key, "display_height") == 0) s->display_height = atoi(value);
    else if (strcmp(key, "main_scene") == 0) snprintf(s->main_scene, sizeof(s->main_scene), "%s", value);
    else if (strcmp(key, "run_mode") == 0) snprintf(s->run_mode, sizeof(s->run_mode), "%s", value);
    else if (strcmp(key, "autosave_seconds") == 0) { int v = atoi(value); s->autosave_seconds = (v >= 10 && v <= 86400) ? v : 0; }
}

int project_file_load(const char *root, project_settings_t *s, char *error, int error_cap) {
    if (root == NULL || !is_dir(root)) { set_error(error, error_cap, "The project folder is unavailable."); return 0; }
    char path[1100];
    snprintf(path, sizeof(path), "%s/%s", root, PROJECT_FILE_NAME);
    project_settings_defaults(s, "", PROJECT_TYPE_MODERN, DEV_SYSTEM_NODES);
    s->format = 0;
    load_context_t ctx = { s, 0, 0 };
    int status = config_file_read(path, FILE_MAX, on_project_line, &ctx);
    if (status == CONFIG_FILE_MISSING) { set_error(error, error_cap, "This folder is not a Rebax project."); return 0; }
    if (status == CONFIG_FILE_TOO_LARGE) { set_error(error, error_cap, "This project file is damaged."); return 0; }
    int saw_type = ctx.saw_type, bad = ctx.bad;
    if (bad) { set_error(error, error_cap, "This project file is damaged."); return 0; }
    if (s->format > PROJECT_FORMAT_VERSION) { set_error(error, error_cap, "This project was made by a newer version of Rebax Engine."); return 0; }
    if (s->format != PROJECT_FORMAT_VERSION || !saw_type) { set_error(error, error_cap, "This is not a valid Rebax project."); return 0; }
    if (project_name_error(s->name) != NULL) folder_name(root, s->name, sizeof(s->name));
    if (s->game_name[0] == '\0' || project_name_error(s->game_name) != NULL) snprintf(s->game_name, sizeof(s->game_name), "%s", s->name);
    if (project_name_error(s->name) != NULL) snprintf(s->name, sizeof(s->name), "Project");
    int dw, dh;
    default_display(s->type, &dw, &dh);
    if (s->display_width <= 0 || s->display_width > 16384) s->display_width = dw;
    if (s->display_height <= 0 || s->display_height > 16384) s->display_height = dh;
    if (!dev_system_is_available(s->dev_system)) { set_error(error, error_cap, "This project uses a development system that is not available yet."); return 0; }

    return 1;
}
