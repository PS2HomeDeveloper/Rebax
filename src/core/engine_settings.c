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

#include "core/engine_settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "filesystem/rebax_fs.h"
#include "filesystem/storage_paths.h"

static engine_settings_t g_settings = {0, "en", "rebax", "system", ""};
static int g_loaded;

static void settings_path(char *out, size_t size) {
    snprintf(out, size, "%s/settings.cfg", rebax_root_dir());
}

void engine_settings_load(void) {
    char path[1024];
    g_settings.ui_scale_percent = 0;
    snprintf(g_settings.language, sizeof(g_settings.language), "en");
    snprintf(g_settings.theme, sizeof(g_settings.theme), "rebax");
    snprintf(g_settings.mode, sizeof(g_settings.mode), "system");
    g_settings.run_window[0] = '\0';
    g_loaded = 1;
    settings_path(path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (f == NULL) return;
    char line[256];
    while (fgets(line, sizeof(line), f) != NULL) {
        char *eq = strchr(line, '=');
        if (eq == NULL) continue;
        *eq = '\0';
        char *value = eq + 1;
        value[strcspn(value, "\r\n")] = '\0';
        if (strcmp(line, "ui_scale") == 0) {
            int v = atoi(value);
            g_settings.ui_scale_percent = (v >= 50 && v <= 300) ? v : 0;
        } else if (strcmp(line, "mode") == 0 && value[0] != '\0') {
            snprintf(g_settings.mode, sizeof(g_settings.mode), "%s", value);
        } else if (strcmp(line, "run_window") == 0 && value[0] != '\0') {
            snprintf(g_settings.run_window, sizeof(g_settings.run_window), "%s", value);
        } else if (strcmp(line, "theme") == 0 && value[0] != '\0') {
            snprintf(g_settings.theme, sizeof(g_settings.theme), "%s", value);
        } else if (strcmp(line, "language") == 0 && value[0] != '\0') {
            snprintf(g_settings.language, sizeof(g_settings.language), "%s", value);
        }
    }
    fclose(f);
}

void engine_settings_save(void) {
    char path[1024], data[256];
    settings_path(path, sizeof(path));
    int n = snprintf(data, sizeof(data), "ui_scale=%d\nlanguage=%s\ntheme=%s\nmode=%s\nrun_window=%s\n", g_settings.ui_scale_percent, g_settings.language, g_settings.theme, g_settings.mode, g_settings.run_window);
    rebax_fs_mkdir_p(rebax_root_dir());
    rebax_fs_write_atomic(path, data, (size_t)n);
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
