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

#ifndef REBAX_HTTPS_CLIENT_H
#define REBAX_HTTPS_CLIENT_H

#include "filesystem/rebax_archive.h"

void rebax_https_set_ca_file(const char *path);
void rebax_https_set_ca_pem(const unsigned char *pem, unsigned long length);

int rebax_https_download_ex(const char *url, const char *dest_path, rebax_progress_fn progress, void *user, const volatile int *cancel, char *error, unsigned long error_cap, int resume);

int rebax_https_download(const char *url, const char *dest_path, rebax_progress_fn progress, void *user, const volatile int *cancel, char *error, unsigned long error_cap);

#endif
