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

#ifndef EDITOR_DIAGNOSTICS_H
#define EDITOR_DIAGNOSTICS_H

#include <stddef.h>

typedef enum { DIAGNOSTIC_ERROR, DIAGNOSTIC_WARNING } diagnostic_severity_t;

typedef struct {
    char file[128];
    int line;
    int column;
    diagnostic_severity_t severity;
    char message[240];
} diagnostic_t;

typedef enum { DIAGNOSTICS_IDLE, DIAGNOSTICS_CHECKING, DIAGNOSTICS_UNAVAILABLE } diagnostics_state_t;

void diagnostics_submit(const char *file_path, const char *title, const char *text, size_t length);
void diagnostics_check_now(void);
void diagnostics_update(void);
void diagnostics_clear(void);
int diagnostics_check_project(void);
void diagnostics_shutdown(void);
int diagnostics_count(void);
const diagnostic_t *diagnostics_get(int index);
int diagnostics_error_count(void);
int diagnostics_warning_count(void);
const char *diagnostics_title(void);
diagnostics_state_t diagnostics_state(void);

#endif
