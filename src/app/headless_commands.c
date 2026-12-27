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
#include <SDL_timer.h>

#include "app/headless_commands.h"
#include "filesystem/rebax_paths.h"
#include "project/project_file.h"
#include "project/current_project.h"
#include "exporters/modern/modern_exporter.h"
#include "exporters/ps1/ps1_exporter.h"
#include "exporters/ps2/ps2_exporter.h"
#include "exporters/common/export_native.h"
#include "editor/core/diagnostics.h"

int headless_commands_run(int argc, char **argv) {
    if (argc < 2 || (strcmp(argv[1], "export") != 0 && strcmp(argv[1], "check") != 0)) return -1;
    if ((strcmp(argv[1], "check") == 0 && argc < 5) || (strcmp(argv[1], "export") == 0 && argc < 6)) {
        fprintf(stderr, "Usage: %s check <project_dir> <platform> <architecture> | export <project_dir> <platform> <architecture|all> <output_dir> [release]\n", argv[0]);
        return 2;
    }
    project_settings_t settings; char error[256];
    if (!project_file_load(argv[2], &settings, error, sizeof(error))) { fprintf(stderr, "[rebax] check failed: %s\n", error); return 1; }
    current_project_set(argv[2], &settings);
    if (strcmp(argv[1], "check") == 0) {
        char sdk_root[1536];
        const char *platform = argv[3];
        if (strcmp(platform, "ps1") == 0 || strcmp(platform, "ps2") == 0)
            snprintf(sdk_root, sizeof(sdk_root), "%s/%s", rebax_sdks_dir(), platform);
        else {
            if (strcmp(platform, "modern") == 0) platform = "linux";
            snprintf(sdk_root, sizeof(sdk_root), "%s/%s-%s", rebax_sdks_dir(), platform, argv[4]);
        }
        if (!export_native_discover(argv[2], sdk_root) && export_native_section_count() > 0) {
            int i;
            fprintf(stderr, "[rebax] check failed: unresolved native headers\n");
            for (i = 0; i < export_native_unresolved_count(); i++)
                fprintf(stderr, "[rebax] unresolved header: %s\n", export_native_unresolved_at(i));
            current_project_clear();
            return 1;
        }
        {
            int problems = diagnostics_check_project();
            if (problems > 0) {
                fprintf(stderr, "[rebax] check failed: %d error(s) in project source\n", problems);
                current_project_clear();
                return 1;
            }
            if (problems < 0) fprintf(stderr, "[rebax] note: source compilation check skipped (SDK or compiler not installed)\n");
        }
        printf("Rebax project is valid: %s (%s), native headers resolved\n", settings.name, project_type_id(settings.type));
        current_project_clear();
        return 0;
    }
    if (argc < 6) { fprintf(stderr, "[rebax] export requires output_dir.\n"); current_project_clear(); return 2; }
    const char *platform = argv[3], *arch = argv[4], *out = argv[5];
    int release = argc > 6 && strcmp(argv[6], "release") == 0;
    int started = 0;
    if (!strcmp(platform, "modern") || !strcmp(platform, "linux") || !strcmp(platform, "windows") || !strcmp(platform, "android") || !strcmp(platform, "macos") || !strcmp(platform, "ios")) {
        if (strcmp(platform, "modern") == 0) platform = "linux";
        if (!strcmp(arch, "all")) {
            static const char *all_linux[] = {"arm64", "arm", "x86", "x86_64"};
            static const char *all_android[] = {"arm64-v8a", "armeabi-v7a", "x86", "x86_64"};
            const char *const *list = !strcmp(platform, "android") ? all_android : all_linux;
            int count = !strcmp(platform, "android") ? 4 : 4;
            started = modern_export_start_multi(settings.name, release, out, platform, list, count);
        } else started = modern_export_start(settings.name, release, out, platform, arch);
        while (modern_export_get_status() == MODERN_EXPORT_RUNNING) { modern_export_update(); SDL_Delay(10); }
        int ok = modern_export_get_status() == MODERN_EXPORT_SUCCESS; current_project_clear(); return started && ok ? 0 : 1;
    }
    if (!strcmp(platform, "ps1")) started = ps1_export_start(settings.name, release, out);
    else if (!strcmp(platform, "ps2")) started = ps2_export_start(settings.name, release, out);
    else { fprintf(stderr, "[rebax] unsupported platform: %s\n", platform); current_project_clear(); return 2; }
    while (started && ((platform[2] == '1' && ps1_export_get_status() == PS1_EXPORT_STATUS_RUNNING) || (platform[2] == '2' && ps2_export_get_status() == PS2_EXPORT_STATUS_RUNNING))) { if (platform[2] == '1') ps1_export_update(); else ps2_export_update(); SDL_Delay(10); }
    int ok = (platform[2] == '1' ? ps1_export_get_status() == PS1_EXPORT_STATUS_SUCCESS : ps2_export_get_status() == PS2_EXPORT_STATUS_SUCCESS);
    current_project_clear(); return started && ok ? 0 : 1;
}
