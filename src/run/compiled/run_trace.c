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

#include "run/compiled/run_trace.h"

#include <stdarg.h>
#include <stdio.h>
#include <time.h>

#include "filesystem/rebax_fs.h"
#include "filesystem/rebax_paths.h"

static void trace_path(char *out, size_t cap) {
    snprintf(out, cap, "%s/run_trace.txt", rebax_logs_dir());
}

void run_trace_reset(void) {
    char path[1200];
    FILE *file;
    rebax_fs_mkdir_p(rebax_logs_dir());
    trace_path(path, sizeof(path));
    file = fopen(path, "w");
    if (file != NULL) fclose(file);
}

void run_trace(const char *format, ...) {
    char path[1200];
    va_list args;
    FILE *file;
    trace_path(path, sizeof(path));
    file = fopen(path, "a");
    if (file == NULL) return;
    fprintf(file, "[editor %ld] ", (long)(clock() * 1000 / CLOCKS_PER_SEC));
    va_start(args, format);
    vfprintf(file, format, args);
    va_end(args);
    fputc('\n', file);
    fclose(file);
}
