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

#include <string.h>
#include <strings.h>

#include "formats/model_formats.h"

static const char *k_extensions[] = { "obj", "gltf", "glb", "fbx", "rp1m", "rp2m" };

int model_formats_count(void) { return (int)(sizeof(k_extensions) / sizeof(k_extensions[0])); }

const char **model_formats_extensions(void) { return k_extensions; }

int model_formats_is_model(const char *path) {
    const char *dot = path != NULL ? strrchr(path, '.') : NULL;
    if (dot == NULL) return 0;
    for (int i = 0; i < model_formats_count(); i++)
        if (strcasecmp(dot + 1, k_extensions[i]) == 0) return 1;
    return 0;
}
