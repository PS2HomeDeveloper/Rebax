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

#ifndef MODEL_LOADER_H
#define MODEL_LOADER_H

typedef struct {
    int vertex_count;
    int triangle_count;
    int edge_count;
    float *vertices;
    unsigned short *triangles;
    float *uvs;
    unsigned short *edges;
} model_data_t;

model_data_t *model_loader_load(const char *path);
const model_data_t *model_loader_get(const char *path);
void model_loader_free(model_data_t *model);
void model_loader_clear_cache(void);

#endif
