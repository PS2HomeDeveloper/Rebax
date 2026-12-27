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

#ifndef ANDROID_LAUNCH_H
#define ANDROID_LAUNCH_H

#include <stddef.h>

typedef enum {
    ANDROID_GAME_STARTING,
    ANDROID_GAME_RUNNING,
    ANDROID_GAME_ENDED,
    ANDROID_GAME_FAILED
} android_game_state_t;

int android_game_supported(void);
int android_game_prepare(char *run_dir, size_t cap, char *error, size_t error_cap);
int android_game_launch(const char *library, int landscape, char *error, size_t error_cap);
android_game_state_t android_game_state(void);
int android_game_read_line(char *line, size_t cap);
int android_game_read_rest(char *line, size_t cap);
void android_game_kill(void);

#endif
