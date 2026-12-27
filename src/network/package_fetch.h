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

#ifndef REBAX_PACKAGE_FETCH_H
#define REBAX_PACKAGE_FETCH_H

#include "filesystem/rebax_archive.h"

typedef struct {
    rebax_progress_fn on_download;
    rebax_progress_fn on_extract;
    void (*on_warning)(const char *text, void *user);
    void *user;
    const volatile int *cancel;
} rebax_fetch_hooks_t;

int rebax_package_download(const char *base_url, const char *file_name, const char *work_dir, const char *dest_path, const rebax_fetch_hooks_t *hooks, char *error, unsigned long error_cap);

int rebax_package_sizes(const char *base_url, const char *work_dir, const char *const *files, int count, unsigned long long *sizes, const volatile int *cancel);

int rebax_package_fetch(const char *base_url, const char *file_name, const char *work_dir, const char *extract_dir, const rebax_fetch_hooks_t *hooks, char *error, unsigned long error_cap);

#endif
