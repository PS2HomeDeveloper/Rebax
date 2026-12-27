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

#include <stdio.h>
#include <string.h>

#include "exporters/common/export_internal.h"
#include "project/current_project.h"

int export_entry_write(const char *src_dir, int write_main, int has_start, int has_update, int has_loaded) {
    char path[1600], symbol[128], chosen[128];
    const project_settings_t *settings = current_project_get_settings();
    int has_scene = export_scene_choose_main(settings != NULL ? settings->main_scene : "", symbol, sizeof(symbol), chosen, sizeof(chosen));
    FILE *file;
    snprintf(path, sizeof(path), "%s/rebax_entry.c", src_dir);
    file = fopen(path, "wb");
    if (file == NULL) {
        log_push("[exporter] FAILED: could not write the start-point source.");
        return 0;
    }
    fputs("#include \"rebax.h\"\n#include \"rebax_scenes.h\"\n\n", file);
    if (has_start) fputs("void rebax_start(void);\n", file);
    if (has_update) fputs("void rebax_update(float delta_time);\n", file);
    if (has_loaded) fputs("void rebax_scene_loaded(const char *scene_name);\n", file);
    fputs("\nvoid rebax_hook_start(void) {\n", file);
    if (has_start) fputs("    rebax_start();\n", file);
    fputs("}\n\nvoid rebax_hook_update(float delta_time) {\n", file);
    if (has_update) fputs("    rebax_update(delta_time);\n", file);
    else fputs("    (void)delta_time;\n", file);
    fputs("}\n\nvoid rebax_hook_scene_loaded(const char *scene_name) {\n", file);
    if (has_loaded) fputs("    rebax_scene_loaded(scene_name);\n", file);
    else fputs("    (void)scene_name;\n", file);
    fputs("}\n", file);
    if (write_main) {
        fputs("\nint main(void) {\n    if (!rebax_init()) return 1;\n", file);
        if (has_scene) fprintf(file, "    scene_switch_to_%s();\n", symbol);
        fputs("    rebax_hook_start();\n    scene_run();\n    rebax_shutdown();\n    return 0;\n}\n", file);
        if (has_scene) log_pushf("[exporter] start point: main scene \"%s\".", chosen);
        else log_push("[exporter] start point: the project has no scenes.");
    }
    fclose(file);
    return 1;
}
