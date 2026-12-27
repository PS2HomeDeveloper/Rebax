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

#ifndef GAME_WINDOW_H
#define GAME_WINDOW_H

void game_window_open(int game_width, int game_height);
void game_window_close(void);
void game_window_set_finished(int finished);
int game_window_is_open(void);
int game_window_close_requested(void);
int game_window_restart_requested(void);

#endif
