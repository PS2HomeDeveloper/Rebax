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

#include "packages/package_version.h"

#include <stdio.h>
#include <string.h>

#define REBAX_STR2(x) #x
#define REBAX_STR(x) REBAX_STR2(x)
#define STAMP_NAME ".rebax-package-version"

static int parse_version(const char *text, int out[3]) {
    out[0] = out[1] = out[2] = 0;
    return sscanf(text, "%d.%d.%d", &out[0], &out[1], &out[2]) >= 2;
}

static int compare_versions(const int a[3], const int b[3]) {
    for (int i = 0; i < 3; i++) {
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    }
    return 0;
}

void package_version_write(const char *package_dir) {
    char path[1600];
    FILE *file;
    snprintf(path, sizeof(path), "%s/%s", package_dir, STAMP_NAME);
    file = fopen(path, "wb");
    if (file == NULL) return;
    fputs(REBAX_STR(REBAX_ENGINE_VERSION) "\n", file);
    fclose(file);
}

pkg_version_t package_version_check(const char *package_dir, char *message, size_t cap) {
    char path[1600], text[64];
    int engine[3], package[3];
    FILE *file;
    size_t length;
    const char *engine_text = REBAX_STR(REBAX_ENGINE_VERSION);
    snprintf(path, sizeof(path), "%s/%s", package_dir, STAMP_NAME);
    file = fopen(path, "rb");
    if (file == NULL) {
        snprintf(message, cap, "The installed SDK package has no version information, so it may be older than the engine (version %s). Remove it in Packages and install it again.", engine_text);
        return PKG_VERSION_UNKNOWN;
    }
    length = fread(text, 1, sizeof(text) - 1, file);
    fclose(file);
    text[length] = '\0';
    while (length > 0 && (text[length - 1] == '\n' || text[length - 1] == '\r' || text[length - 1] == ' ')) text[--length] = '\0';
    if (!parse_version(text, package) || !parse_version(engine_text, engine)) {
        snprintf(message, cap, "The installed SDK package version could not be read. Remove it in Packages and install it again.");
        return PKG_VERSION_UNKNOWN;
    }
    int order = compare_versions(package, engine);
    if (order < 0) {
        snprintf(message, cap, "The installed SDK package (version %s) is older than the engine (version %s). Remove it in Packages and install it again to get the matching version.", text, engine_text);
        return PKG_VERSION_OLDER;
    }
    if (order > 0) {
        snprintf(message, cap, "The installed SDK package (version %s) is newer than the engine (version %s). Some files it relies on may have changed; updating the engine is recommended.", text, engine_text);
        return PKG_VERSION_NEWER;
    }
    message[0] = '\0';
    return PKG_VERSION_OK;
}
