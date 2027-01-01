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

#include "formats/model/model_read.h"
#include "formats/model/rpm/rpm_format.h"

model_scene_t *model_read(const char *path, model_report_t *report) {
    const char *dot = path != NULL ? strrchr(path, '.') : NULL;
    if (dot == NULL) return NULL;
    if (strcasecmp(dot, ".obj") == 0) return model_read_obj(path, report);
    if (strcasecmp(dot, ".gltf") == 0 || strcasecmp(dot, ".glb") == 0) return model_read_gltf(path, report);
    if (strcasecmp(dot, ".fbx") == 0) return model_read_fbx(path, report);
    if (strcasecmp(dot, ".rp1m") == 0 || strcasecmp(dot, ".rp2m") == 0) return rpm_read(path, report);
    return NULL;
}
