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

#ifndef NODES_EDITOR_SPRITE2D_H
#define NODES_EDITOR_SPRITE2D_H
#include "nodes/node_registry.h"
int sprite2d_editor_hit_test(const node_property_value_t *values, int property_count,
                              int screen_x, int screen_y, int pivot_x, int pivot_y,
                              float viewport_zoom);
#endif
