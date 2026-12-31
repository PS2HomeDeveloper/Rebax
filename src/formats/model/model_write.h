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

#ifndef MODEL_WRITE_H
#define MODEL_WRITE_H

#include "formats/model/model_scene.h"

int model_write(const model_scene_t *scene, const char *path, model_report_t *report);
int model_write_obj(const model_scene_t *scene, const char *path, model_report_t *report);
int model_write_glb(const model_scene_t *scene, const char *path, model_report_t *report);
int model_write_fbx(const model_scene_t *scene, const char *path, model_report_t *report);

#endif
