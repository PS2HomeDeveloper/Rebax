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

#ifndef VIEWPORT_SETTINGS_H
#define VIEWPORT_SETTINGS_H

typedef enum {
    VIEWPORT_SETTING_FOV,
    VIEWPORT_SETTING_NEAR,
    VIEWPORT_SETTING_FAR,
    VIEWPORT_SETTING_MOVE_SPEED,
    VIEWPORT_SETTING_SENSITIVITY,
    VIEWPORT_SETTING_ZOOM_SPEED,
    VIEWPORT_SETTING_INERTIA,
    VIEWPORT_SETTING_ZOOM_TO_CURSOR,
    VIEWPORT_SETTING_COUNT
} viewport_setting_t;

int viewport_setting_get(viewport_setting_t id);
void viewport_setting_set(viewport_setting_t id, int value);
int viewport_setting_min(viewport_setting_t id);
int viewport_setting_max(viewport_setting_t id);
int viewport_setting_default(viewport_setting_t id);
const char *viewport_setting_label(viewport_setting_t id);
void viewport_settings_reset(void);
void viewport_settings_save(void);

float viewport_fov_degrees(void);
float viewport_near_plane(void);
float viewport_far_plane(void);
float viewport_move_speed(void);
float viewport_look_factor(void);
float viewport_zoom_factor(void);
float viewport_inertia(void);
int viewport_zoom_to_cursor(void);

#endif
