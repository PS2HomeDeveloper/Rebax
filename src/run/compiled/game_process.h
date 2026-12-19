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

#ifndef GAME_PROCESS_H
#define GAME_PROCESS_H

#include <stddef.h>

int game_process_supported(void);
int game_process_start(const char *executable, const char *work_dir, char *error, size_t error_cap);
int game_process_read_line(char *line, size_t cap);
int game_process_alive(int *exit_code);
void game_process_kill(void);

#endif
