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

#include "app/engine_settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "filesystem/config_file.h"
#include "filesystem/rebax_fs.h"
#include "filesystem/rebax_paths.h"

#define EXTRA_MAX 64
#define EXTRA_KEY_MAX 40
#define EXTRA_VALUE_MAX 900

typedef struct {
    char key[EXTRA_KEY_MAX];
    char value[EXTRA_VALUE_MAX];
} extra_entry_t;

static engine_settings_t g_settings = {0, "en", "rebax", "system", ""};
static extra_entry_t g_extra[EXTRA_MAX];
static int g_extra_count;
static int g_loaded;

static void settings_path(char *out, size_t size) {
    snprintf(out, size, "%s/settings.cfg", rebax_root_dir());
}

static extra_entry_t *find_extra(const char *key) {
    for (int i = 0; i < g_extra_count; i++) if (strcmp(g_extra[i].key, key) == 0) return &g_extra[i];
    return NULL;
}

static int store_extra(const char *key, const char *value) {
    extra_entry_t *entry = find_extra(key);
    if (entry == NULL) {
        if (g_extra_count >= EXTRA_MAX || strlen(key) >= EXTRA_KEY_MAX) return 0;
        entry = &g_extra[g_extra_count++];
        snprintf(entry->key, sizeof(entry->key), "%s", key);
        entry->value[0] = '\0';
    } else if (strcmp(entry->value, value) == 0) {
        return 0;
    }
    snprintf(entry->value, sizeof(entry->value), "%s", value);
    return 1;
}

static void on_line(const char *key, const char *value, void *user) {
    (void)user;
    if (strcmp(key, "ui_scale") == 0) {
        int v = atoi(value);
        g_settings.ui_scale_percent = (v >= 50 && v <= 300) ? v : 0;
    } else if (strcmp(key, "mode") == 0 && value[0] != '\0') {
        snprintf(g_settings.mode, sizeof(g_settings.mode), "%s", value);
    } else if (strcmp(key, "run_window") == 0 && value[0] != '\0') {
        snprintf(g_settings.run_window, sizeof(g_settings.run_window), "%s", value);
    } else if (strcmp(key, "theme") == 0 && value[0] != '\0') {
        snprintf(g_settings.theme, sizeof(g_settings.theme), "%s", value);
    } else if (strcmp(key, "language") == 0 && value[0] != '\0') {
        snprintf(g_settings.language, sizeof(g_settings.language), "%s", value);
    } else {
        store_extra(key, value);
    }
}

void engine_settings_load(void) {
    char path[1024];
    g_settings.ui_scale_percent = 0;
    snprintf(g_settings.language, sizeof(g_settings.language), "en");
    snprintf(g_settings.theme, sizeof(g_settings.theme), "rebax");
    snprintf(g_settings.mode, sizeof(g_settings.mode), "system");
    g_settings.run_window[0] = '\0';
    g_extra_count = 0;
    g_loaded = 1;
    settings_path(path, sizeof(path));
    config_file_read(path, 256 * 1024, on_line, NULL);
}

void engine_settings_save(void) {
    char path[1024];
    config_file_writer_t writer;
    settings_path(path, sizeof(path));
    config_file_writer_init(&writer);
    config_file_writer_int(&writer, "ui_scale", g_settings.ui_scale_percent);
    config_file_writer_text(&writer, "language", g_settings.language);
    config_file_writer_text(&writer, "theme", g_settings.theme);
    config_file_writer_text(&writer, "mode", g_settings.mode);
    config_file_writer_text(&writer, "run_window", g_settings.run_window);
    for (int i = 0; i < g_extra_count; i++) config_file_writer_text(&writer, g_extra[i].key, g_extra[i].value);
    rebax_fs_mkdir_p(rebax_root_dir());
    config_file_writer_save(&writer, path);
    config_file_writer_free(&writer);
}

const engine_settings_t *engine_settings_get(void) {
    if (!g_loaded) engine_settings_load();
    return &g_settings;
}

void engine_settings_set_ui_scale(int percent) {
    engine_settings_get();
    g_settings.ui_scale_percent = percent;
    engine_settings_save();
}

void engine_settings_set_language(const char *code) {
    engine_settings_get();
    snprintf(g_settings.language, sizeof(g_settings.language), "%s", code);
    engine_settings_save();
}

void engine_settings_set_mode(const char *id) {
    engine_settings_get();
    snprintf(g_settings.mode, sizeof(g_settings.mode), "%s", id);
    engine_settings_save();
}

void engine_settings_set_theme(const char *id) {
    engine_settings_get();
    snprintf(g_settings.theme, sizeof(g_settings.theme), "%s", id);
    engine_settings_save();
}

void engine_settings_set_run_window(const char *id) {
    engine_settings_get();
    snprintf(g_settings.run_window, sizeof(g_settings.run_window), "%s", id);
    engine_settings_save();
}

int engine_settings_run_inside_editor(void) {
    const engine_settings_t *settings = engine_settings_get();
    if (strcmp(settings->run_window, "inside") == 0) return 1;
    if (strcmp(settings->run_window, "separate") == 0) return 0;
#if defined(__ANDROID__)
    return 1;
#else
    return 0;
#endif
}

const char *engine_settings_get_text(const char *key, const char *fallback) {
    engine_settings_get();
    const extra_entry_t *entry = find_extra(key);
    return entry != NULL ? entry->value : fallback;
}

int engine_settings_get_int(const char *key, int fallback) {
    const char *text = engine_settings_get_text(key, NULL);
    return text != NULL && text[0] != '\0' ? atoi(text) : fallback;
}

int engine_settings_put_text(const char *key, const char *value) {
    engine_settings_get();
    return store_extra(key, value != NULL ? value : "");
}

int engine_settings_put_int(const char *key, int value) {
    char text[16];
    snprintf(text, sizeof(text), "%d", value);
    return engine_settings_put_text(key, text);
}

void engine_settings_set_text(const char *key, const char *value) {
    if (engine_settings_put_text(key, value)) engine_settings_save();
}

void engine_settings_set_int(const char *key, int value) {
    if (engine_settings_put_int(key, value)) engine_settings_save();
}
