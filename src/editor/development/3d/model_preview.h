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


#ifndef MODEL_PREVIEW_H
#define MODEL_PREVIEW_H

#include "render/shape_draw.h"

void model_preview_open(const char *path);
void model_preview_close(void);
int model_preview_is_active(void);
int model_preview_update(int x, int y, int w, int h);
void model_preview_draw(const shape_draw_camera_t *camera, int x, int y, int w, int h);

#endif
