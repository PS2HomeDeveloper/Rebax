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
#include <stdlib.h>

#include "run/run_settings.h"
#include "app/engine_settings.h"

#define DEFAULT_ADDRESS "192.168.0.10"

int run_settings_valid_address(const char *address) {
    int parts = 0, value = 0, digits = 0;
    if (!address) return 0;
    for (const char *p = address;; p++) {
        if (*p >= '0' && *p <= '9') { value = value * 10 + (*p - '0'); digits++; if (digits > 3 || value > 255) return 0; }
        else if (*p == '.' || *p == '\0') {
            if (!digits) return 0;
            parts++; value = 0; digits = 0;
            if (*p == '\0') break;
        } else return 0;
    }
    return parts == 4;
}

const char *run_settings_ps2_address(void) {
    const char *address = engine_settings_get_text("ps2_address", DEFAULT_ADDRESS);
    return run_settings_valid_address(address) ? address : DEFAULT_ADDRESS;
}

void run_settings_set_ps2_address(const char *address) {
    if (!run_settings_valid_address(address)) return;
    engine_settings_set_text("ps2_address", address);
}

int run_settings_ps2_configured(void) { return engine_settings_get_int("ps2_configured", 0) ? 1 : 0; }

void run_settings_set_ps2_configured(int configured) { engine_settings_set_int("ps2_configured", configured ? 1 : 0); }

static const char *emulator_key(project_type_t system) {
    if (system == PROJECT_TYPE_PS2) return "emulator_ps2";
    if (system == PROJECT_TYPE_PS1) return "emulator_ps1";
    return NULL;
}

const char *run_settings_emulator_id(project_type_t system) {
    const char *key = emulator_key(system);
    return key != NULL ? engine_settings_get_text(key, "") : "";
}

void run_settings_set_emulator_id(project_type_t system, const char *id) {
    const char *key = emulator_key(system);
    if (key != NULL) engine_settings_set_text(key, id != NULL ? id : "");
}

static void path_key(const char *emulator_id, char *out, size_t size) {
    snprintf(out, size, "path_%.30s", emulator_id != NULL ? emulator_id : "");
}

const char *run_settings_emulator_path(const char *emulator_id) {
    char key[48];
    path_key(emulator_id, key, sizeof(key));
    return engine_settings_get_text(key, "");
}

void run_settings_set_emulator_path(const char *emulator_id, const char *path) {
    char key[48];
    path_key(emulator_id, key, sizeof(key));
    engine_settings_set_text(key, path != NULL ? path : "");
}
