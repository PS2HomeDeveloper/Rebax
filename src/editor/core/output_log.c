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
#include "editor/core/output_log.h"

#define OUTPUT_LOG_MAX 2000
#define OUTPUT_LOG_LINE 220

static char g_lines[OUTPUT_LOG_MAX][OUTPUT_LOG_LINE];
static int g_head = 0;
static int g_count = 0;
static int g_serial = 0;
static int g_activate = 0;

void output_log_push(const char *line) {
    if (line == NULL || line[0] == '\0') return;
    snprintf(g_lines[(g_head + g_count) % OUTPUT_LOG_MAX], OUTPUT_LOG_LINE, "%s", line);
    if (g_count < OUTPUT_LOG_MAX) g_count++;
    else g_head = (g_head + 1) % OUTPUT_LOG_MAX;
    g_serial++;
}

void output_log_error(const char *line) {
    output_log_push(line);
    g_activate = 1;
}

void output_log_clear(void) {
    g_head = 0;
    g_count = 0;
    g_serial++;
    g_activate = 1;
}

int output_log_count(void) { return g_count; }

const char *output_log_get(int index) {
    if (index < 0 || index >= g_count) return "";
    return g_lines[(g_head + index) % OUTPUT_LOG_MAX];
}

int output_log_serial(void) { return g_serial; }

int output_log_take_activate(void) {
    int v = g_activate;
    g_activate = 0;
    return v;
}
