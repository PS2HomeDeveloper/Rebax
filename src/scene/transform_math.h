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

#ifndef SCENE_TRANSFORM_MATH_H
#define SCENE_TRANSFORM_MATH_H

/* Layout: position xyz, rotation xyz (radians), scale xyz */
void transform3d_to_world(const float parent[9], float local[9]);
void transform3d_world_position_to_local(const float parent[9], const float world[3], float local[3]);

#endif
