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

#include "formats/model/model_write.h"

int model_write(const model_scene_t *scene, const char *path, model_report_t *report) {
    const char *dot = path != NULL ? strrchr(path, '.') : NULL;
    if (scene == NULL || dot == NULL) return 0;
    if (strcasecmp(dot, ".obj") == 0) return model_write_obj(scene, path, report);
    if (strcasecmp(dot, ".glb") == 0) return model_write_glb(scene, path, report);
    if (strcasecmp(dot, ".fbx") == 0) return model_write_fbx(scene, path, report);
    return 0;
}
