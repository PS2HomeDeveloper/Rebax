/*
 *  ____  _____ ____    _    __  __
 * |  _ \| ____| __ )  / \   \ \/ /
 * | |_) |  _| |  _ \ / _ \   \  /
 * |  _ <| |___| |_) / ___ \  /  \
 * |_| \_\\_____|____/_/   \_\/_/\_\
 *
 * Rebax Engine
 * Copyright (c) 2026 PS2HomeDeveloper
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef REBAX_MODERN_EXPORTER_H
#define REBAX_MODERN_EXPORTER_H

#include <stddef.h>

typedef enum {
    MODERN_EXPORT_IDLE,
    MODERN_EXPORT_RUNNING,
    MODERN_EXPORT_SUCCESS,
    MODERN_EXPORT_FAILED
} modern_export_status_t;

int modern_export_start(const char *name, int release, const char *output_dir,
                        const char *platform, const char *architecture);
int modern_export_start_multi(const char *name, int release, const char *output_dir,
                              const char *platform, const char *const *architectures, int count);
int modern_export_start_run(const char *output_dir, const char *platform, const char *architecture, const char *run_log);
const char *modern_export_run_binary(void);
void modern_export_release_run_files(void);
void modern_export_update(void);
void modern_export_cancel(void);
modern_export_status_t modern_export_get_status(void);
const char *modern_export_current_architecture(void);
int modern_export_architecture_index(void);
int modern_export_architecture_count(void);

int modern_diagnostics_prepare(const char *work_dir, const char *relative_source, int width, int height,
                               char *command, size_t command_cap, char *message, size_t message_cap);

#endif
