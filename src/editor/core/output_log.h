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

#ifndef EDITOR_OUTPUT_LOG_H
#define EDITOR_OUTPUT_LOG_H

void output_log_push(const char *line);
void output_log_clear(void);
void output_log_error(const char *line);
int output_log_count(void);
const char *output_log_get(int index);
int output_log_serial(void);
int output_log_take_activate(void);

#endif
