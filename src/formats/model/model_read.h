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

#ifndef MODEL_READ_H
#define MODEL_READ_H

#include "formats/model/model_scene.h"

model_scene_t *model_read(const char *path, model_report_t *report);
model_scene_t *model_read_obj(const char *path, model_report_t *report);
model_scene_t *model_read_gltf(const char *path, model_report_t *report);
model_scene_t *model_read_fbx(const char *path, model_report_t *report);

#endif
