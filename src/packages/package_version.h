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

#ifndef PACKAGE_VERSION_H
#define PACKAGE_VERSION_H

#include <stddef.h>

typedef enum {
    PKG_VERSION_OK,
    PKG_VERSION_NEWER,
    PKG_VERSION_OLDER,
    PKG_VERSION_UNKNOWN
} pkg_version_t;

void package_version_write(const char *package_dir);
pkg_version_t package_version_check(const char *package_dir, char *message, size_t cap);

#endif
