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

#ifndef DEVELOPMENT_3D_H
#define DEVELOPMENT_3D_H

#include "render/shape_draw.h"

void development_3d_update(int x, int y, int w, int h);

void development_3d_draw(int x, int y, int w, int h);

int development_3d_project(float world_x, float world_y, float world_z,
                         int cam_x, int cam_y, int cam_w, int cam_h,
                         int *out_screen_x, int *out_screen_y);

void development_3d_frame(const float center[3], float radius);

void development_3d_get_camera(shape_draw_camera_t *camera, int cam_x, int cam_y, int cam_w, int cam_h);

#endif
