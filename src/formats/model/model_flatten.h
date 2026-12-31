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

#ifndef MODEL_FLATTEN_H
#define MODEL_FLATTEN_H

#include "formats/model/model_scene.h"

typedef void (*model_flatten_fn)(void *user, int node, const model_mesh_t *mesh, const model_primitive_t *primitive, const float *positions, const float *normals);

void model_flatten(const model_scene_t *scene, model_flatten_fn callback, void *user);
int model_flatten_world_matrices(const model_scene_t *scene, float *out);

#endif
