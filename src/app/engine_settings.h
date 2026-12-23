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

#ifndef ENGINE_SETTINGS_H
#define ENGINE_SETTINGS_H

typedef struct {
    int ui_scale_percent;
    char language[16];
    char theme[24];
    char mode[12];
    char run_window[12];
} engine_settings_t;

void engine_settings_load(void);
void engine_settings_save(void);
const engine_settings_t *engine_settings_get(void);
void engine_settings_set_ui_scale(int percent);
void engine_settings_set_language(const char *code);
void engine_settings_set_mode(const char *id);
void engine_settings_set_theme(const char *id);
void engine_settings_set_run_window(const char *id);
int engine_settings_run_inside_editor(void);

const char *engine_settings_get_text(const char *key, const char *fallback);
int engine_settings_get_int(const char *key, int fallback);
int engine_settings_put_text(const char *key, const char *value);
int engine_settings_put_int(const char *key, int value);
void engine_settings_set_text(const char *key, const char *value);
void engine_settings_set_int(const char *key, int value);

#endif
