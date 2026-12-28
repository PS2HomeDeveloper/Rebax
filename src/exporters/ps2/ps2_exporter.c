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

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>
#include <ctype.h>

#if defined(_WIN32)
#include <io.h>
#endif

#include <stdarg.h>

#include "exporters/ps2/ps2_exporter.h"
#include "exporters/ps2/ps2_build.h"
#include "project/current_project.h"
#include "filesystem/rebax_paths.h"
#include "packages/package_version.h"
#include "filesystem/rebax_fs.h"
#include "exporters/common/node_source.h"
#include "filesystem/rebax_fs.h"

#pragma GCC diagnostic ignored "-Wformat-truncation"

#include "exporters/common/export_internal.h"
#include "exporters/common/export_native.h"

export_state_t g_state = EXPORT_STATE_IDLE;
static int g_build_started;
export_shell_step_t g_step;
char g_exe_name[128];
int g_is_release;
char g_output_dir[1024];
static char g_toolchain_root[1536];
static char g_sdk_standard_root[1536];
static char g_sdk_graphics_root[1536];

static void resolve_ps2_roots(void) {
    snprintf(g_toolchain_root, sizeof(g_toolchain_root), "%s/gcc-ps2", rebax_toolchains_dir());
    snprintf(g_sdk_standard_root, sizeof(g_sdk_standard_root), "%s/ps2/standard", rebax_sdks_dir());
    snprintf(g_sdk_graphics_root, sizeof(g_sdk_graphics_root), "%s/ps2/graphics", rebax_sdks_dir());
}
char g_build_dir[1536];
char g_nodes_src_dir[1536];
char g_used_types[EXPORT_MAX_USED_TYPES][64];
int g_used_types_count;
char g_sdk_types[EXPORT_MAX_USED_TYPES][64];
int g_sdk_types_count;
char g_image_paths[EXPORT_MAX_IMAGE_PATHS][1024];
int g_image_paths_count;
export_image_spec_t g_image_specs[EXPORT_MAX_IMAGE_PATHS];
char g_extra_libs[EXPORT_MAX_EXTRA_FLAGS][512];
int g_extra_libs_count;
char g_extra_incs[EXPORT_MAX_EXTRA_FLAGS][512];
int g_extra_incs_count;
int g_needs_image_loader;
int g_needs_engine_context_stub;

int ps2_export_start(const char *exe_name, int is_release, const char *output_dir) {
    if (g_state != EXPORT_STATE_IDLE && g_state != EXPORT_STATE_SUCCESS && g_state != EXPORT_STATE_FAILED) {
        return 0;
    }
    if (!current_project_is_open()) {
        return 0;
    }

    log_reset();
    g_build_started = 0;
    export_trace_begin();
    export_trace("trace: export start");

    strncpy(g_exe_name, exe_name, sizeof(g_exe_name) - 1);
    g_exe_name[sizeof(g_exe_name) - 1] = '\0';
    g_is_release = is_release;
    strncpy(g_output_dir, output_dir, sizeof(g_output_dir) - 1);
    g_output_dir[sizeof(g_output_dir) - 1] = '\0';

    resolve_ps2_roots();
    {
        char sdk_root[1536];
        snprintf(sdk_root, sizeof(sdk_root), "%s/ps2", rebax_sdks_dir());
        node_source_use("ps2", sdk_root);
        snprintf(g_nodes_src_dir, sizeof(g_nodes_src_dir), "%s/rebax/systems/nodes/src", sdk_root);
    }

    strncpy(g_build_dir, rebax_temp_export_dir(), sizeof(g_build_dir) - 1);
    g_build_dir[sizeof(g_build_dir) - 1] = '\0';

    {
        if (!rebax_fs_mkdir_p(g_build_dir)) { g_state=EXPORT_STATE_FAILED; return 0; }
        DIR *old=opendir(g_build_dir);
        if (old) { struct dirent *e; while((e=readdir(old))) { if(!strcmp(e->d_name,".")||!strcmp(e->d_name,"..")) continue; char q[1600]; snprintf(q,sizeof(q),"%s/%s",g_build_dir,e->d_name); rebax_fs_remove_recursive(q); } closedir(old); }
    }

    export_trace("trace: workspace cleaned");
    export_scene_reset();
    g_used_types_count = 0;
    g_sdk_types_count = 0;
    g_needs_image_loader = 0;
    g_prebuilt_objects_count = 0;
    g_needs_engine_context_stub = 0;
    g_extra_libs_count = 0;
    g_extra_incs_count = 0;
    g_image_paths_count = 0;
    memset(g_image_specs, 0, sizeof(g_image_specs));

    log_pushf("[exporter] starting export: %s (%s)", g_exe_name, g_is_release ? "Release" : "Debug");
    {
        char sdk_check_message[400], sdk_check_dir[1536];
        snprintf(sdk_check_dir, sizeof(sdk_check_dir), "%s/ps2", rebax_sdks_dir());
        pkg_version_t sdk_check = package_version_check(sdk_check_dir, sdk_check_message, sizeof(sdk_check_message));
        if (sdk_check == PKG_VERSION_NEWER) log_pushf("[exporter] WARNING: %s", sdk_check_message);
        if (sdk_check == PKG_VERSION_OLDER || sdk_check == PKG_VERSION_UNKNOWN) {
            log_pushf("[exporter] FAILED: %s", sdk_check_message);
            g_state = EXPORT_STATE_FAILED;
            return 1;
        }
    }
    g_state = EXPORT_STATE_PREPARE_BUILD;
    return 1;
}

void ps2_export_cancel(void) {
    shell_step_cancel(&g_step);
    ps2_build_cancel();
    g_build_started = 0;
    if (g_state != EXPORT_STATE_IDLE) {
        log_push("[exporter] export cancelled by user.");
    }
    g_state = EXPORT_STATE_IDLE;
}

ps2_export_status_t ps2_export_get_status(void) {
    switch (g_state) {
        case EXPORT_STATE_IDLE:    return PS2_EXPORT_STATUS_IDLE;
        case EXPORT_STATE_SUCCESS: return PS2_EXPORT_STATUS_SUCCESS;
        case EXPORT_STATE_FAILED:  return PS2_EXPORT_STATUS_FAILED;
        default:            return PS2_EXPORT_STATUS_RUNNING;
    }
}

void ps2_export_update(void) {
    int ok;

    switch (g_state) {

        case EXPORT_STATE_IDLE:
        case EXPORT_STATE_SUCCESS:
        case EXPORT_STATE_FAILED:
            return;

        case EXPORT_STATE_PREPARE_BUILD: {
            log_push("[exporter] converting project scenes to native code...");
            const char *project_root = current_project_get_path();

            char src_dir[1536];
            snprintf(src_dir, sizeof(src_dir), "%s/src", g_build_dir);
            if (!rebax_fs_mkdir_p(src_dir)) { g_state=EXPORT_STATE_FAILED; return; }

            g_used_types_count = 0;
            log_pushf("[exporter] project folder: %s", project_root);
            export_trace("trace: converting scenes");
            if (!export_scenes_generate(project_root, src_dir)) {
                log_push("[exporter] FAILED: could not write the scene code.");
                g_state = EXPORT_STATE_FAILED;
                return;
            }
            for (int i = 0; i < g_used_types_count; i++) {
                log_pushf("[exporter] scene usage found: %s", g_used_types[i]);
            }

            export_trace("trace: copying node sources");
            if (!export_nodes_copy_matched(src_dir)) {
                log_push("[exporter] FAILED: one or more used node types have no matching source file.");
                g_state = EXPORT_STATE_FAILED;
                return;
            }
            export_trace("trace: copying project sources");
            if (!export_project_copy_sources(project_root, src_dir)) {
                g_state = EXPORT_STATE_FAILED;
                return;
            }
            {
                char sdk_root[1536];
                snprintf(sdk_root, sizeof(sdk_root), "%s/..", g_sdk_standard_root);
                export_native_discover(src_dir, sdk_root);
                export_native_resolve_sdk_flags(sdk_root);
            }
            if (!export_native_finish(src_dir)) {
                log_push("[exporter] FAILED: the project needs exactly one main function.");
                g_state = EXPORT_STATE_FAILED;
                return;
            }

            if (g_image_paths_count > 0) {
                log_push("[exporter] converting project images to embedded raw pixel data...");
                if (!export_assets_convert_images(src_dir)) {
                    log_push("[exporter] FAILED: one or more image paths could not be read/decoded.");
                    g_state = EXPORT_STATE_FAILED;
                    return;
                }
            }

            if (g_needs_engine_context_stub) {
                export_codegen_write_engine_context_impl(src_dir);
            }

            log_push("[exporter] build directory ready - starting compilation...");
            g_state = EXPORT_STATE_BUILD;
            return;
        }

        case EXPORT_STATE_BUILD: {
            if (!g_build_started) {
                char src_dir[1536], output[1600], include_project[1600];
                snprintf(src_dir, sizeof(src_dir), "%s/src", g_build_dir);
                snprintf(output, sizeof(output), "%s/%s.elf", src_dir, g_exe_name);
                snprintf(include_project, sizeof(include_project), "-I%s/project", src_dir);

                const char *incs[EXPORT_MAX_EXTRA_FLAGS + 1];
                const char *libs[EXPORT_MAX_EXTRA_FLAGS];
                int inc_count = 0, lib_count = 0;
                incs[inc_count++] = include_project;
                for (int i = 0; i < g_extra_incs_count; i++) incs[inc_count++] = g_extra_incs[i];
                for (int i = 0; i < g_extra_libs_count; i++) libs[lib_count++] = g_extra_libs[i];

                ps2_build_config_t config;
                memset(&config, 0, sizeof(config));
                config.kind = PS2_BUILD_EE_ELF;
                config.toolchain_root = g_toolchain_root;
                config.sdk_standard_root = g_sdk_standard_root;
                config.sdk_graphics_root = g_sdk_graphics_root;
                config.work_dir = src_dir;
                config.output = output;
                config.release = g_is_release;
                config.incs = incs;
                config.inc_count = inc_count;
                config.libs = libs;
                config.lib_count = lib_count;
                const char *objects[EXPORT_MAX_PREBUILT];
                for (int i = 0; i < g_prebuilt_objects_count; i++) objects[i] = g_prebuilt_objects[i];
                config.objects = objects;
                config.object_count = g_prebuilt_objects_count;

                export_trace("trace: starting build");
                if (!ps2_build_start(&config)) {
                    export_trace("trace: build start failed");
                    log_push("[exporter] FAILED: could not prepare the build.");
                    g_state = EXPORT_STATE_FAILED;
                    return;
                }
                g_build_started = 1;
            }

            if (!ps2_build_poll(&ok)) {
                g_build_started = 0;
                if (!ok) {
                    log_push("[exporter] FAILED: build failed - see output above for the exact error.");
                    g_state = EXPORT_STATE_FAILED;
                    return;
                }
                log_push("[exporter] build succeeded.");
                g_state = EXPORT_STATE_COPY_OUTPUT;
            }
            return;
        }

        case EXPORT_STATE_STRIP:
            g_state = EXPORT_STATE_COPY_OUTPUT;
            return;

        case EXPORT_STATE_COPY_OUTPUT: {
            char src_dir[1536];
            snprintf(src_dir, sizeof(src_dir), "%s/src", g_build_dir);

            if (!rebax_fs_mkdir_p(g_output_dir)) { g_state=EXPORT_STATE_FAILED; return; }

            char elf_src[1600], elf_dst[1600];
            snprintf(elf_src,sizeof(elf_src),"%s/%s.elf",src_dir,g_exe_name);
            snprintf(elf_dst,sizeof(elf_dst),"%s/%s.elf",g_output_dir,g_exe_name);
            if (!rebax_fs_copy_file(elf_src,elf_dst)) { g_state=EXPORT_STATE_FAILED; return; }

            log_pushf("[exporter] done - %s/%s.elf", g_output_dir, g_exe_name);
            g_state = EXPORT_STATE_SUCCESS;
            return;
        }
    }
}
