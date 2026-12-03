/*
 *  ____  _____ ____    _    __  __
 * |  _ \\| ____| __ )  / \\   \\ \/ /
 * | |_) |  _| |  _ \\ / _ \\   \\  / 
 * |  _ <| |___| |_) / ___ \\  /  \\ 
 * |_| \\_\\_____|____/_/   \\_\\/_/\\_\\
 *
 * Rebax Engine
 * Copyright (c) 2026 PS2HomeDeveloper
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#define _POSIX_C_SOURCE 200809L

#include "exporters/compiler/modern/modern_internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32)
#include <strings.h>
#include <sys/stat.h>
#endif

#include "exporters/common/export_internal.h"
#include "filesystem/rebax_fs.h"
#include "project/current_project.h"

static const char *dynamic_linker(const char *triple) {
    if (strstr(triple, "aarch64")) return "/lib/ld-linux-aarch64.so.1";
    if (strstr(triple, "armv7")) return "/lib/ld-linux-armhf.so.3";
    if (strstr(triple, "i686")) return "/lib/ld-linux.so.2";
    return "/lib64/ld-linux-x86-64.so.2";
}

static int require_sdk_file(const char *dir, const char *name, const char *label) {
    char path[MODERN_PATH_CAP];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    return modern_require_file(path, label);
}

static int configure(const modern_config_t *config) {
    modern_appendf(g_modern_link_pre, sizeof(g_modern_link_pre), "--target=%s -nostdlib -pie -fuse-ld=lld -Wl,--eh-frame-hdr -Wl,--dynamic-linker=%s", config->triple, dynamic_linker(config->triple));
    modern_appendf(g_modern_link_pre, sizeof(g_modern_link_pre), " -Wl,--gc-sections%s", g_modern_release ? " -s" : "");
    modern_appendf(g_modern_compile_flags, sizeof(g_modern_compile_flags), " -fPIE -nostdlibinc -isystem \"%s/include\"", config->standard);
    modern_appendf(g_modern_cxx_flags, sizeof(g_modern_cxx_flags), "-isystem \"%s/include/c++\"", config->runtime);
    modern_appendf(g_modern_link_pre, sizeof(g_modern_link_pre), " \"%s/lib/Scrt1.o\" \"%s/lib/crti.o\" \"%s/lib/crtbeginS.o\"", config->standard, config->standard, config->runtime);
    modern_appendf(g_modern_link_post, sizeof(g_modern_link_post), "-L\"%s/lib\" -L\"%s/lib\" -L\"%s/lib\" -lSDL2 -l:libstdc++.a -l:libm.so.6 -l:libdl.so.2 -l:libpthread.so.0 -l:librt.so.1 -l:libc.so.6 -l:libc_nonshared.a -lgcc -lgcc_eh \"%s/lib/crtendS.o\" \"%s/lib/crtn.o\"", config->graphics, config->runtime, config->standard, config->runtime, config->standard);
    if (!require_sdk_file(config->standard, "lib/Scrt1.o", "Linux startup object Scrt1.o")) return 0;
    if (!require_sdk_file(config->standard, "lib/crti.o", "Linux startup object crti.o")) return 0;
    if (!require_sdk_file(config->standard, "lib/crtn.o", "Linux startup object crtn.o")) return 0;
    if (!require_sdk_file(config->standard, "lib/libc.so.6", "Linux C library")) return 0;
    if (!require_sdk_file(config->standard, "lib/libc_nonshared.a", "Linux C library support archive")) return 0;
    if (!require_sdk_file(config->runtime, "lib/crtbeginS.o", "Linux startup object crtbeginS.o")) return 0;
    if (!require_sdk_file(config->runtime, "lib/crtendS.o", "Linux startup object crtendS.o")) return 0;
    if (!require_sdk_file(config->runtime, "lib/libgcc.a", "Linux compiler runtime")) return 0;
    if (!require_sdk_file(config->runtime, "lib/libstdc++.a", "Linux C++ standard library")) return 0;
    if (!require_sdk_file(config->graphics, "lib/libSDL2.a", "Linux SDL2 static library")) return 0;
    modern_appendf(g_modern_link_post, sizeof(g_modern_link_post), " -Wl,-rpath,'$ORIGIN'");
    return 1;
}

static void link_output(char *out, size_t cap) {
    snprintf(out, cap, "%s/%s", g_build_dir, g_modern_product_name);
}

static int package(void) {
    char bundle[MODERN_PATH_CAP], source[MODERN_PATH_CAP], destination[MODERN_PATH_CAP];
    if (!modern_package_desktop(g_modern_product_name, 1, bundle, sizeof(bundle))) return 0;
    snprintf(source, sizeof(source), "%s/graphics/lib/libSDL2.a", g_modern_sdk_root);
    if (!modern_is_regular_file(source)) {
        snprintf(source, sizeof(source), "%s/graphics/lib/libSDL2.so", g_modern_sdk_root);
        if (modern_is_regular_file(source)) {
            snprintf(destination, sizeof(destination), "%s/libSDL2.so", bundle);
            if (!modern_copy_checked(source, destination, "SDL2 runtime")) return 0;
        }
        snprintf(source, sizeof(source), "%s/graphics/lib/libiconv.so", g_modern_sdk_root);
        if (modern_is_regular_file(source)) {
            snprintf(destination, sizeof(destination), "%s/libiconv.so", bundle);
            if (!modern_copy_checked(source, destination, "iconv runtime")) return 0;
        }
    }
    log_pushf("[modern] desktop export ready: %s", bundle);
    return 1;
}

const modern_platform_t modern_platform_linux = { "linux", NULL, configure, NULL, link_output, package };
