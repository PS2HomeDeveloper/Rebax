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

#include "project/project_create.h"

#include <stdio.h>
#include <string.h>

#include "filesystem/rebax_fs.h"
#include "filesystem/path_utils.h"
#include "project/project_file.h"

#define DEFAULT_SCENE "scene_version=1\nnode_count=0\n\n"
#define DEFAULT_SCENE_FILE "main.rscene"
#define DEFAULT_NATIVE_SOURCE "#include <rebax.h>\n#include <rebax_scenes.h>\n\nint main(void) {\n    if (!rebax_init()) return 1;\n    scene_main_load();\n    while (rebax_begin_frame()) {\n        scene_main_update(rebax_delta_time());\n        scene_main_draw();\n        rebax_end_frame();\n    }\n    scene_main_unload();\n    rebax_shutdown();\n    return 0;\n}\n"

project_create_result_t project_create(const project_create_options_t *o) {
    if (o == NULL || o->base_path == NULL || o->base_path[0] == '\0' || project_name_error(o->name) != NULL)
        return PROJECT_CREATE_ERROR_INVALID_INPUT;
    if ((unsigned)o->type >= PROJECT_TYPE_COUNT || !dev_system_is_available(o->dev_system))
        return PROJECT_CREATE_ERROR_INVALID_INPUT;

    char root[1100], path[1200];
    char folder[PROJECT_NAME_MAX + 8];
    project_folder_from_name(o->name, folder, (int)sizeof(folder));
    path_utils_join(root, (int)sizeof(root), o->base_path, folder);

    snprintf(path, sizeof(path), "%s/%s", root, PROJECT_FILE_NAME);
    if (rebax_fs_exists(path)) return PROJECT_CREATE_ERROR_EXISTS;

    if (!rebax_fs_mkdir_p(root)) return PROJECT_CREATE_ERROR_MKDIR;
    project_path_assets(root, path, sizeof(path));
    if (!rebax_fs_mkdir_p(path)) return PROJECT_CREATE_ERROR_MKDIR;
    snprintf(path, sizeof(path), "%s/%s", root, PROJECT_SCENES_DIR);
    if (!rebax_fs_mkdir_p(path)) return PROJECT_CREATE_ERROR_MKDIR;
    project_path_meta(root, path, sizeof(path));
    if (!rebax_fs_mkdir_p(path)) return PROJECT_CREATE_ERROR_MKDIR;

    snprintf(path, sizeof(path), "%s/%s/%s", root, PROJECT_SCENES_DIR, DEFAULT_SCENE_FILE);
    const char *scene_text = DEFAULT_SCENE;
    if (!rebax_fs_exists(path) && !rebax_fs_write_atomic(path, scene_text, strlen(scene_text)))
        return PROJECT_CREATE_ERROR_FILE;

    if (o->dev_system == DEV_SYSTEM_NATIVE) {
        snprintf(path, sizeof(path), "%s/source", root);
        if (!rebax_fs_mkdir_p(path)) return PROJECT_CREATE_ERROR_MKDIR;
        snprintf(path, sizeof(path), "%s/source/main.c", root);
        if (!rebax_fs_exists(path) && !rebax_fs_write_atomic(path, DEFAULT_NATIVE_SOURCE, strlen(DEFAULT_NATIVE_SOURCE)))
            return PROJECT_CREATE_ERROR_FILE;
    }

    project_settings_t settings;
    project_settings_defaults(&settings, o->name, o->type, o->dev_system);
    if (!project_file_save(root, &settings)) return PROJECT_CREATE_ERROR_FILE;
    return PROJECT_CREATE_OK;
}

const char *project_create_error_text(project_create_result_t result) {
    switch (result) {
        case PROJECT_CREATE_OK: return "";
        case PROJECT_CREATE_ERROR_INVALID_INPUT: return "The project name or location is not valid.";
        case PROJECT_CREATE_ERROR_EXISTS: return "A project already exists in this location.";
        case PROJECT_CREATE_ERROR_MKDIR: return "Could not create the project folders.";
        default: return "Could not write the project files.";
    }
}
