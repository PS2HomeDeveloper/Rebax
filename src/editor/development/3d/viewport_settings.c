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

#include "editor/development/3d/viewport_settings.h"
#include "app/engine_settings.h"

typedef struct {
    const char *key;
    const char *label;
    int min, max, fallback;
} setting_info_t;

static const setting_info_t g_info[VIEWPORT_SETTING_COUNT] = {
    { "viewport_fov", "Field of view", 30, 120, 60 },
    { "viewport_near_clip", "Near clip", 1, 100, 1 },
    { "viewport_far", "Far clip", 100, 20000, 5000 },
    { "viewport_move_speed", "Movement speed", 5, 400, 40 },
    { "viewport_sensitivity", "Mouse sensitivity", 20, 300, 100 },
    { "viewport_zoom_speed", "Zoom speed", 20, 300, 100 },
    { "viewport_inertia", "Inertia", 0, 100, 25 },
    { "viewport_zoom_cursor", "Zoom toward cursor", 0, 1, 1 }
};

int viewport_setting_min(viewport_setting_t id) { return g_info[id].min; }
int viewport_setting_max(viewport_setting_t id) { return g_info[id].max; }
int viewport_setting_default(viewport_setting_t id) { return g_info[id].fallback; }
const char *viewport_setting_label(viewport_setting_t id) { return g_info[id].label; }

int viewport_setting_get(viewport_setting_t id) {
    int value = engine_settings_get_int(g_info[id].key, g_info[id].fallback);
    if (value < g_info[id].min) value = g_info[id].min;
    if (value > g_info[id].max) value = g_info[id].max;
    return value;
}

void viewport_setting_set(viewport_setting_t id, int value) {
    if (value < g_info[id].min) value = g_info[id].min;
    if (value > g_info[id].max) value = g_info[id].max;
    engine_settings_put_int(g_info[id].key, value);
}

void viewport_settings_save(void) {
    engine_settings_save();
}

void viewport_settings_reset(void) {
    for (int i = 0; i < VIEWPORT_SETTING_COUNT; i++) viewport_setting_set((viewport_setting_t)i, g_info[i].fallback);
}

float viewport_fov_degrees(void) { return (float)viewport_setting_get(VIEWPORT_SETTING_FOV); }
float viewport_near_plane(void) { return (float)viewport_setting_get(VIEWPORT_SETTING_NEAR) * 0.01f; }
float viewport_far_plane(void) { return (float)viewport_setting_get(VIEWPORT_SETTING_FAR); }
float viewport_move_speed(void) { return (float)viewport_setting_get(VIEWPORT_SETTING_MOVE_SPEED) * 0.1f; }
float viewport_look_factor(void) { return (float)viewport_setting_get(VIEWPORT_SETTING_SENSITIVITY) * 0.01f; }
float viewport_zoom_factor(void) { return (float)viewport_setting_get(VIEWPORT_SETTING_ZOOM_SPEED) * 0.01f; }
float viewport_inertia(void) { return (float)viewport_setting_get(VIEWPORT_SETTING_INERTIA) * 0.01f; }
int viewport_zoom_to_cursor(void) { return viewport_setting_get(VIEWPORT_SETTING_ZOOM_TO_CURSOR); }
