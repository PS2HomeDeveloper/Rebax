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

#ifndef PROJECT_MAIN_SCENE_H
#define PROJECT_MAIN_SCENE_H

#include "project/project_file.h"

#define PROJECT_MAIN_SCENE_LIST_MAX 64

int project_main_scene_list(char names[][PROJECT_SCENE_NAME_MAX], int max);
void project_main_scene_effective(char *out, int cap);
int project_main_scene_set(const char *name);
void project_main_scene_renamed(const char *old_path, const char *new_path);
void project_main_scene_removed(const char *path);

#endif
