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

#ifndef PROJECT_WORKSPACE_H
#define PROJECT_WORKSPACE_H

#define PROJECT_WORKSPACE_MAX_SCENES 16
#define PROJECT_WORKSPACE_MAX_SCRIPTS 12
#define PROJECT_WORKSPACE_MAX_SECTIONS 16

void project_workspace_load(const char *root);
void project_workspace_save(void);
void project_workspace_clear(void);
int project_workspace_exists(void);

void project_workspace_set_tab(int tab);
int project_workspace_tab(void);

void project_workspace_set_scenes(const char *const *paths, int count, int active);
int project_workspace_scene_count(void);
int project_workspace_scene(int index, char *out, int cap);
int project_workspace_active_scene(void);

void project_workspace_set_scripts(const char *const *paths, const int *lines, const int *columns, int count, int active);
int project_workspace_script_count(void);
int project_workspace_script(int index, char *out, int cap, int *line, int *column);
int project_workspace_active_script(void);

void project_workspace_set_sections(const char *const *dirs, int count);
int project_workspace_section_count(void);
const char *project_workspace_section(int index);

void project_workspace_set_export(const char *platform_id, int release, const char *folder);
const char *project_workspace_export_platform(void);
int project_workspace_export_release(void);
const char *project_workspace_export_folder(void);

#endif
