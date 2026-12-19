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

#ifndef COMPILED_RUNNER_H
#define COMPILED_RUNNER_H

int compiled_runner_start(void);
void compiled_runner_update(void);
void compiled_runner_stop(void);
int compiled_runner_is_running(void);
int compiled_runner_is_building(void);
const char *compiled_runner_status(void);
const char *compiled_runner_error(void);

#endif
