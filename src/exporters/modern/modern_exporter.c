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

#include "exporters/modern/modern_internal.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32)
#include <strings.h>
#endif
#if !defined(_WIN32)
#include <sys/stat.h>
#endif

#include "exporters/common/export_internal.h"
#include "exporters/common/node_source.h"
#include "exporters/common/export_native.h"
#include "filesystem/rebax_fs.h"
#include "filesystem/rebax_paths.h"
#include "project/current_project.h"
#include "project/project_types.h"
#include "libraries/apk/apk_pack.h"
#include "packages/package_version.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#define MODERN_MAX_SOURCES 192
#define MODERN_MAX_ACTIVE 4

typedef struct {
    char source[MODERN_PATH_CAP];
    char object[MODERN_PATH_CAP];
    char command[MODERN_COMMAND_CAP];
    export_shell_step_t process;
    int started;
    int done;
} modern_compile_job_t;

static const char *const ANDROID_ARCHES[] = { "arm64-v8a", "armeabi-v7a", "x86", "x86_64" };
static const char *const LINUX_ARCHES[] = { "arm64", "arm", "x86", "x86_64" };
static const char *const WINDOWS_ARCHES[] = { "arm64", "arm", "x86", "x86_64" };
static const char *const MACOS_ARCHES[] = { "arm64", "x86_64" };
static const char *const IOS_ARCHES[] = { "arm64", "x86_64" };
static const modern_target_t MODERN_TARGETS[] = {
    { "android", "android-arm64-v8a", "aarch64-linux-android21", "aarch64-linux-android", PROJECT_PLATFORM_ANDROID, 4, ANDROID_ARCHES },
    { "linux", "linux-arm64", "aarch64-linux-gnu", "", PROJECT_PLATFORM_LINUX, 4, LINUX_ARCHES },
    { "windows", "windows-arm64", "aarch64-w64-mingw32", "", PROJECT_PLATFORM_WINDOWS, 4, WINDOWS_ARCHES },
    { "macos", "macos-arm64", "arm64-apple-macos11", "", PROJECT_PLATFORM_MACOS, 2, MACOS_ARCHES },
    { "ios", "ios-arm64", "arm64-apple-ios13.0", "", PROJECT_PLATFORM_IOS, 2, IOS_ARCHES }
};

static modern_compile_job_t g_jobs[MODERN_MAX_SOURCES];
static int g_job_count;
static int g_next_job;
static int g_running_jobs;
static int g_failed_jobs;
static int g_prebuilt_usable;
static char g_modern_triple[96];
char g_modern_source_dir[MODERN_PATH_CAP];
char g_modern_sdk_root[MODERN_PATH_CAP];
char g_modern_output_dir[MODERN_PATH_CAP];
char g_modern_product_name[128];
static char g_modern_compiler[MODERN_PATH_CAP];
char g_modern_compile_flags[8192];
char g_modern_cxx_flags[2048];
char g_modern_link_pre[8192];
char g_modern_link_post[12288];
char g_modern_target[24];
char g_modern_arch[32];
char g_modern_link_output[MODERN_PATH_CAP];
int g_modern_release;
int g_modern_target_index;
static int g_modern_arch_index;
modern_export_status_t g_modern_status = MODERN_EXPORT_IDLE;
static char g_architectures[4][32];
int g_modern_architecture_count;
int g_modern_architecture_index;
char g_modern_apk_stage[MODERN_PATH_CAP];
int g_modern_run;
static int g_run_request;
char g_modern_run_log[MODERN_PATH_CAP];
char g_modern_run_binary[MODERN_PATH_CAP];

static void append_quoted(char *out, size_t cap, const char *value) {
#if defined(_WIN32)
    modern_appendf(out, cap, "\"");
    for (const char *p = value; *p; p++) {
        if (*p == '"') modern_appendf(out, cap, "\\\"");
        else modern_appendf(out, cap, "%c", *p);
    }
    modern_appendf(out, cap, "\"");
#else
    modern_appendf(out, cap, "'");
    for (const char *p = value; *p; p++) {
        if (*p == '\'') modern_appendf(out, cap, "'\\''");
        else modern_appendf(out, cap, "%c", *p);
    }
    modern_appendf(out, cap, "'");
#endif
}

static void append_sdk_expanded_flag(char *out, size_t cap, const char *flag) {
    static const char marker[] = "${REBAX_SDK_ROOT}";
    const char *p = flag;
    while (*p) {
        if (strncmp(p, marker, sizeof(marker) - 1) == 0) {
            modern_appendf(out, cap, "\"%s\"", g_modern_sdk_root);
            p += sizeof(marker) - 1;
        } else {
            modern_appendf(out, cap, "%c", *p++);
        }
    }
}

static const modern_target_t *find_target(const char *platform, int *index) {
    for (int i = 0; i < (int)(sizeof(MODERN_TARGETS) / sizeof(MODERN_TARGETS[0])); i++) {
        if (strcmp(MODERN_TARGETS[i].name, platform) == 0) {
            if (index) *index = i;
            return &MODERN_TARGETS[i];
        }
    }
    return NULL;
}

static const char *platform_sdk_name(const modern_target_t *target, int arch_index) {
    static const char *const android[] = { "android-arm64-v8a", "android-armeabi-v7a", "android-x86", "android-x86_64" };
    static const char *const linux[] = { "linux-arm64", "linux-arm", "linux-x86", "linux-x86_64" };
    static const char *const windows[] = { "windows-arm64", "windows-arm", "windows-x86", "windows-x86_64" };
    static const char *const macos[] = { "macos-arm64", "macos-x86_64" };
    static const char *const ios[] = { "ios-arm64", "ios-simulator-x86_64" };
    if (strcmp(target->name, "android") == 0) return android[arch_index];
    if (strcmp(target->name, "linux") == 0) return linux[arch_index];
    if (strcmp(target->name, "windows") == 0) return windows[arch_index];
    if (strcmp(target->name, "macos") == 0) return macos[arch_index];
    return ios[arch_index];
}

static const char *target_triple(const modern_target_t *target, int arch_index) {
    static const char *const android[] = { "aarch64-linux-android21", "armv7a-linux-androideabi21", "i686-linux-android21", "x86_64-linux-android21" };
    static const char *const linux[] = { "aarch64-linux-gnu", "armv7-linux-gnueabihf", "i686-linux-gnu", "x86_64-linux-gnu" };
    static const char *const windows[] = { "aarch64-w64-mingw32", "armv7-w64-mingw32", "i686-w64-mingw32", "x86_64-w64-mingw32" };
    static const char *const macos[] = { "arm64-apple-macos11", "x86_64-apple-macos11" };
    static const char *const ios[] = { "arm64-apple-ios13.0", "x86_64-apple-ios13.0-simulator" };
    if (strcmp(target->name, "android") == 0) return android[arch_index];
    if (strcmp(target->name, "linux") == 0) return linux[arch_index];
    if (strcmp(target->name, "windows") == 0) return windows[arch_index];
    if (strcmp(target->name, "macos") == 0) return macos[arch_index];
    return ios[arch_index];
}

static void slugify(const char *value, char *out, size_t cap) {
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)value; *p && n + 1 < cap; p++) {
        int invalid = *p < 32 || strchr("/\\:*?\"<>|", *p) != NULL;
        if (invalid) {
            if (n > 0 && out[n - 1] != '_') out[n++] = '_';
        } else {
            out[n++] = (char)*p;
        }
    }
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '_' || out[n - 1] == '.')) n--;
    if (n == 0) { snprintf(out, cap, "game"); return; }
    out[n] = '\0';
}

static int set_compiler(void) {
    char path[MODERN_PATH_CAP], target_path[MODERN_PATH_CAP];
#if defined(_WIN32)
    const char *suffix = ".exe";
#else
    const char *suffix = "";
#endif
    snprintf(target_path, sizeof(target_path), "%s/%s-%s/clang/bin/clang%s", rebax_toolchains_dir(), g_modern_target, g_modern_arch, suffix);
    snprintf(path, sizeof(path), "%s", target_path);
    if (!modern_is_regular_file(path)) snprintf(path, sizeof(path), "%s/clang/bin/clang%s", rebax_toolchains_dir(), suffix);
    if (!modern_is_regular_file(path)) {
        log_pushf("[modern] FAILED: clang is missing for %s-%s. Install a target compiler at %s or the shared host compiler at %s/clang/bin/clang%s.",
                  g_modern_target, g_modern_arch, target_path, rebax_toolchains_dir(), suffix);
        g_modern_status = MODERN_EXPORT_FAILED;
        return 0;
    }
    snprintf(g_modern_compiler, sizeof(g_modern_compiler), "%s", path);
    return 1;
}

static const modern_platform_t *current_platform(void) {
    static const modern_platform_t *const platforms[] = { &modern_platform_android, &modern_platform_linux, &modern_platform_windows, &modern_platform_macos, &modern_platform_ios };
    return platforms[g_modern_target_index];
}

static int configure_flags(const modern_target_t *target, int arch_index) {
    modern_config_t config;
    const modern_platform_t *platform = current_platform();
    config.triple = target_triple(target, arch_index);
    config.libdir = modern_target_libdir(target, arch_index);
    config.arch_index = arch_index;
    snprintf(config.standard, sizeof(config.standard), "%s/standard", g_modern_sdk_root);
    snprintf(config.runtime, sizeof(config.runtime), "%s/runtime", g_modern_sdk_root);
    snprintf(config.graphics, sizeof(config.graphics), "%s/graphics", g_modern_sdk_root);
    snprintf(config.empty_sysroot, sizeof(config.empty_sysroot), "%s/modern-empty-sysroot", rebax_temp_export_dir());
    snprintf(g_modern_triple, sizeof(g_modern_triple), "%s", config.triple);
    g_modern_compile_flags[0] = g_modern_cxx_flags[0] = g_modern_link_pre[0] = g_modern_link_post[0] = '\0';
    rebax_fs_mkdir_p(config.empty_sysroot);

    modern_appendf(g_modern_compile_flags, sizeof(g_modern_compile_flags), "--target=%s -std=c11 -Wall -Wextra -DSDL_MAIN_HANDLED=1", config.triple);
    if (g_modern_release) modern_appendf(g_modern_compile_flags, sizeof(g_modern_compile_flags), " -Os -DNDEBUG -ffunction-sections -fdata-sections");
    else modern_appendf(g_modern_compile_flags, sizeof(g_modern_compile_flags), " -O0 -g -ffunction-sections -fdata-sections");
    if (!platform->configure(&config)) return 0;
    modern_appendf(g_modern_compile_flags, sizeof(g_modern_compile_flags), " -I\"%s\" -I\"%s/graphics/include\" -I\"%s/graphics/include/SDL2\"", g_modern_source_dir, g_modern_sdk_root, g_modern_sdk_root);
    {
        char prelude[128];
        export_prelude_flags(g_modern_source_dir, prelude, sizeof(prelude));
        modern_appendf(g_modern_compile_flags, sizeof(g_modern_compile_flags), "%s", prelude);
    }
    for (int i = 0; i < g_extra_incs_count; i++) {
        modern_appendf(g_modern_compile_flags, sizeof(g_modern_compile_flags), " ");
        append_sdk_expanded_flag(g_modern_compile_flags, sizeof(g_modern_compile_flags), g_extra_incs[i]);
    }
    return 1;
}

static void build_compile_command(modern_compile_job_t *job) {
    job->command[0] = '\0';
    append_quoted(job->command, sizeof(job->command), g_modern_compiler);
    int is_cpp = strstr(job->source, ".cpp") != NULL || strstr(job->source, ".cc") != NULL || strstr(job->source, ".cxx") != NULL;
    modern_appendf(job->command, sizeof(job->command), " %s %s %s -c ", is_cpp ? g_modern_cxx_flags : "", g_modern_compile_flags,
                   is_cpp ? "-x c++ -std=c++17 -fno-exceptions -fno-rtti" : "");
    append_quoted(job->command, sizeof(job->command), job->source);
    modern_appendf(job->command, sizeof(job->command), " -o ");
    append_quoted(job->command, sizeof(job->command), job->object);
    modern_appendf(job->command, sizeof(job->command), " 2>&1");
}

static int add_compile_job(const char *source, const char *object) {
    if (g_job_count >= MODERN_MAX_SOURCES) {
        log_pushf("[modern] FAILED: the export contains more than %d C source files.", MODERN_MAX_SOURCES);
        g_modern_status = MODERN_EXPORT_FAILED;
        return 0;
    }
    modern_compile_job_t *job = &g_jobs[g_job_count++];
    memset(job, 0, sizeof(*job));
    snprintf(job->source, sizeof(job->source), "%s", source);
    snprintf(job->object, sizeof(job->object), "%s", object);
    build_compile_command(job);
    return 1;
}

static void collect_source(const char *path, void *user_data) {
    (void)user_data;
    size_t length = strlen(path);
    int is_c = length >= 2 && strcmp(path + length - 2, ".c") == 0;
    int is_cpp = (length >= 4 && strcmp(path + length - 4, ".cpp") == 0) ||
                 (length >= 3 && strcmp(path + length - 3, ".cc") == 0) ||
                 (length >= 4 && strcmp(path + length - 4, ".cxx") == 0);
    if ((!is_c && !is_cpp) || g_modern_status == MODERN_EXPORT_FAILED) return;
    char object[MODERN_PATH_CAP];
    snprintf(object, sizeof(object), "%s/app_%03d.o", g_build_dir, g_job_count);
    add_compile_job(path, object);
}

static void reset_shared_export_data(void) {
    export_scene_reset();
    g_used_types_count = 0;
    g_sdk_types_count = 0;
    g_image_paths_count = 0;
    g_extra_libs_count = 0;
    g_extra_incs_count = 0;
    g_prebuilt_objects_count = 0;
    g_needs_image_loader = 0;
    g_needs_engine_context_stub = 0;
    memset(g_image_specs, 0, sizeof(g_image_specs));
}

static int prepare_prebuilt(void) {
    char path[MODERN_PATH_CAP], line[256], expected[160];
    g_prebuilt_usable = 0;
    snprintf(path, sizeof(path), "%s/rebax/obj/manifest.txt", g_modern_sdk_root);
    snprintf(expected, sizeof(expected), "target=%s", g_modern_triple);
    FILE *file = fopen(path, "r");
    if (file != NULL) {
        while (fgets(line, sizeof(line), file) != NULL) {
            size_t length = strlen(line);
            while (length > 0 && (line[length - 1] == '\n' || line[length - 1] == '\r')) line[--length] = '\0';
            if (strcmp(line, expected) == 0) g_prebuilt_usable = 1;
        }
        fclose(file);
    }
    if (!g_prebuilt_usable) {
        log_pushf("[modern] FAILED: the SDK package for %s-%s has no matching precompiled runtime; reinstall the SDK package.", g_modern_target, g_modern_arch);
        return 0;
    }
    log_pushf("[modern] using the precompiled SDK objects for %s-%s.", g_modern_target, g_modern_arch);
    return 1;
}

static int write_scene_data(const char *project_root) {
    g_used_types_count = 0;
    log_pushf("[modern] project folder: %s", project_root);
    if (!export_scenes_generate(project_root, g_modern_source_dir)) {
        log_push("[modern] FAILED: could not write the scene code.");
        return 0;
    }
    for (int i = 0; i < g_used_types_count; i++) {
        log_pushf("[modern] scene usage found: %s", g_used_types[i]);
    }
    return 1;
}

static void write_c_string(FILE *file, const char *text, size_t limit) {
    size_t n = 0;
    fputc('"', file);
    for (const char *p = text; *p != '\0' && n + 2 < limit; p++) {
        if (*p == '"' || *p == '\\') { fputc('\\', file); n++; }
        if ((unsigned char)*p >= 32) { fputc(*p, file); n++; }
    }
    fputc('"', file);
}

static void write_project_config(FILE *config, int width, int height, const char *title) {
    char assets[MODERN_PATH_CAP];
    assets[0] = '\0';
    if (g_modern_run && strcmp(g_modern_target, "android") == 0) {
        const char *project = current_project_get_path();
        if (project != NULL) snprintf(assets, sizeof(assets), "%s/assets", project);
    }
    fputs("#include \"rebax_project_config.h\"\n\nconst rebax_project_config_t rebax_project_config = { ", config);
    write_c_string(config, title, 160);
    fprintf(config, ", %d, %d, ", width, height);
    write_c_string(config, assets, sizeof(assets));
    fputs(" };\n", config);
}

static int write_run_entry(void) {
    char path[MODERN_PATH_CAP];
    snprintf(path, sizeof(path), "%s/rebax_run_entry.c", g_modern_source_dir);
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        log_push("[modern] FAILED: could not create the run helper source.");
        return 0;
    }
    fputs("#include <stdio.h>\n", file);
    if (g_modern_run_log[0] != '\0') {
        fputs("#if defined(__ANDROID__)\n#define REBAX_RUN_LOG \"", file);
        for (const char *p = g_modern_run_log; *p; p++) {
            if (*p == '\\' || *p == '"') fputc('\\', file);
            fputc(*p, file);
        }
        fputs("\"\n#endif\n", file);
    }
    fputs("__attribute__((constructor)) static void rebax_run_init(void) {\n"
          "#if defined(REBAX_RUN_LOG)\n"
          "    freopen(REBAX_RUN_LOG, \"a\", stdout);\n"
          "    freopen(REBAX_RUN_LOG, \"a\", stderr);\n"
          "#endif\n"
          "    setvbuf(stdout, NULL, _IONBF, 0);\n"
          "    setvbuf(stderr, NULL, _IONBF, 0);\n"
          "}\n", file);
    {
        char trace_path[MODERN_PATH_CAP];
        snprintf(trace_path, sizeof(trace_path), "%s/run_trace.txt", rebax_logs_dir());
        fputs("#if defined(__ANDROID__)\n#define REBAX_RUN_TRACE_PATH ", file);
        write_c_string(file, trace_path, sizeof(trace_path));
        fputs("\n#endif\n", file);
    }
    fputs("#if defined(__ANDROID__)\n"
          "#include <SDL2/SDL.h>\n"
          "static void rebax_trace(const char *text) {\n"
          "    FILE *log = fopen(REBAX_RUN_TRACE_PATH, \"a\");\n"
          "    if (log == NULL) return;\n"
          "    fprintf(log, \"[game] %s\\n\", text);\n"
          "    fclose(log);\n"
          "}\n"
          "static void SDLCALL rebax_log_to_trace(void *user, int category, SDL_LogPriority priority, const char *message) {\n"
          "    (void)user;\n"
          "    (void)category;\n"
          "    (void)priority;\n"
          "    rebax_trace(message);\n"
          "}\n"
          "#define REBAX_RUN_EXPORT __attribute__((visibility(\"default\")))\n"
          "extern int SDL_main(int argc, char *argv[]);\n"
          "static int g_run_x, g_run_y, g_run_buttons;\n"
          "extern void (*rebax_present_hook)(void);\n"
          "static SDL_mutex *g_frame_lock;\n"
          "static unsigned char *g_frames[3];\n"
          "static int g_frame_size, g_frame_w, g_frame_h, g_frame_pitch, g_frame_serial, g_frame_ready = -1, g_frame_reading = -1;\n"
          "static void rebax_run_present(void) {\n"
          "    SDL_Window *window = SDL_GetWindowFromID(1);\n"
          "    SDL_Surface *surface;\n"
          "    int size, pick = 0;\n"
          "    if (window == NULL || g_frame_lock == NULL) return;\n"
          "    surface = (SDL_Surface *)SDL_GetWindowData(window, \"_SDL_DummySurface\");\n"
          "    if (surface == NULL || surface->pixels == NULL) {\n"
          "        static int noted;\n"
          "        if (!noted) { noted = 1; rebax_trace(\"present: the window has no drawing surface\"); }\n"
          "        return;\n"
          "    }\n"
          "    {\n"
          "        static int noted;\n"
          "        if (!noted) {\n"
          "            char text[80];\n"
          "            noted = 1;\n"
          "            snprintf(text, sizeof(text), \"first frame presented: %dx%d\", surface->w, surface->h);\n"
          "            rebax_trace(text);\n"
          "        }\n"
          "    }\n"
          "    size = surface->pitch * surface->h;\n"
          "    SDL_LockMutex(g_frame_lock);\n"
          "    if (size > g_frame_size) {\n"
          "        for (int i = 0; i < 3; i++) {\n"
          "            SDL_free(g_frames[i]);\n"
          "            g_frames[i] = (unsigned char *)SDL_malloc((size_t)size);\n"
          "        }\n"
          "        g_frame_size = g_frames[0] != NULL && g_frames[1] != NULL && g_frames[2] != NULL ? size : 0;\n"
          "        g_frame_ready = -1;\n"
          "        g_frame_reading = -1;\n"
          "    }\n"
          "    while (pick == g_frame_ready || pick == g_frame_reading) pick++;\n"
          "    SDL_UnlockMutex(g_frame_lock);\n"
          "    if (g_frame_size == 0) return;\n"
          "    SDL_memcpy(g_frames[pick], surface->pixels, (size_t)size);\n"
          "    SDL_LockMutex(g_frame_lock);\n"
          "    g_frame_ready = pick;\n"
          "    g_frame_w = surface->w;\n"
          "    g_frame_h = surface->h;\n"
          "    g_frame_pitch = surface->pitch;\n"
          "    g_frame_serial++;\n"
          "    SDL_UnlockMutex(g_frame_lock);\n"
          "}\n"
          "#include <unistd.h>\n"
          "extern void (*rebax_overlay_hook)(SDL_Renderer *renderer);\n"
          "static volatile int g_bar_on, g_bar_track, g_bar_w = 1, g_bar_h = 1;\n"
          "static volatile Uint32 g_bar_until;\n"
          "static float g_bar_start;\n"
          "static SDL_FingerID g_bar_finger;\n"
          "static int g_bar_watching;\n"
          "static Uint32 SDLCALL rebax_bar_force(Uint32 interval, void *param) {\n"
          "    (void)interval;\n"
          "    (void)param;\n"
          "    _exit(0);\n"
          "    return 0;\n"
          "}\n"
          "static void rebax_bar_leave(void) {\n"
          "    SDL_Event event;\n"
          "    SDL_memset(&event, 0, sizeof(event));\n"
          "    event.type = SDL_QUIT;\n"
          "    SDL_PushEvent(&event);\n"
          "    SDL_AddTimer(1500, rebax_bar_force, NULL);\n"
          "}\n"
          "static void rebax_bar_button(int *x, int *y, int *size) {\n"
          "    int base = g_bar_w < g_bar_h ? g_bar_w : g_bar_h;\n"
          "    int bar = base * 28 / 100;\n"
          "    *size = bar * 70 / 100;\n"
          "    *x = g_bar_w - bar + (bar - *size) / 2;\n"
          "    *y = g_bar_h / 2 - *size / 2;\n"
          "}\n"
          "static int SDLCALL rebax_bar_watch(void *data, SDL_Event *event) {\n"
          "    float fx, fy;\n"
          "    (void)data;\n"
          "    if (event->type != SDL_FINGERDOWN && event->type != SDL_FINGERMOTION && event->type != SDL_FINGERUP) return 0;\n"
          "    fx = event->tfinger.x;\n"
          "    fy = event->tfinger.y;\n"
          "    if (event->type == SDL_FINGERDOWN) {\n"
          "        if (g_bar_on) {\n"
          "            int bx, by, size, pad, px = (int)(fx * (float)g_bar_w), py = (int)(fy * (float)g_bar_h);\n"
          "            rebax_bar_button(&bx, &by, &size);\n"
          "            pad = size / 5;\n"
          "            if (px >= bx - pad && px < bx + size + pad && py >= by - pad && py < by + size + pad) rebax_bar_leave();\n"
          "            else g_bar_until = SDL_GetTicks() + 4000;\n"
          "        } else if (fx > 0.88f) {\n"
          "            g_bar_track = 1;\n"
          "            g_bar_finger = event->tfinger.fingerId;\n"
          "            g_bar_start = fx;\n"
          "        }\n"
          "    } else if (event->type == SDL_FINGERMOTION) {\n"
          "        if (g_bar_track && event->tfinger.fingerId == g_bar_finger && g_bar_start - fx > 0.04f) {\n"
          "            g_bar_on = 1;\n"
          "            g_bar_until = SDL_GetTicks() + 4000;\n"
          "            g_bar_track = 0;\n"
          "        }\n"
          "    } else {\n"
          "        g_bar_track = 0;\n"
          "    }\n"
          "    return 0;\n"
          "}\n"
          "static void rebax_bar_thick_line(SDL_Renderer *renderer, int x1, int y1, int x2, int y2, int t) {\n"
          "    for (int i = -t / 2; i <= t / 2; i++) {\n"
          "        SDL_RenderDrawLine(renderer, x1, y1 + i, x2, y2 + i);\n"
          "        SDL_RenderDrawLine(renderer, x1 + i, y1, x2 + i, y2);\n"
          "    }\n"
          "}\n"
          "static void rebax_bar_draw(SDL_Renderer *renderer) {\n"
          "    SDL_Rect viewport, clip, panel;\n"
          "    SDL_BlendMode blend;\n"
          "    Uint8 r, g, b, a;\n"
          "    float sx, sy;\n"
          "    int lw, lh, w = 0, h = 0, bx, by, size, bar, clipped, cx, cy, len, thick;\n"
          "    Uint32 now = SDL_GetTicks();\n"
          "    int hint = now < 3500;\n"
          "    if (!g_bar_watching) {\n"
          "        SDL_AddEventWatch(rebax_bar_watch, NULL);\n"
          "        g_bar_watching = 1;\n"
          "    }\n"
          "    if (renderer == NULL || SDL_GetRenderTarget(renderer) != NULL) return;\n"
          "    SDL_RenderGetLogicalSize(renderer, &lw, &lh);\n"
          "    SDL_RenderGetViewport(renderer, &viewport);\n"
          "    SDL_RenderGetScale(renderer, &sx, &sy);\n"
          "    clipped = SDL_RenderIsClipEnabled(renderer);\n"
          "    SDL_RenderGetClipRect(renderer, &clip);\n"
          "    SDL_GetRenderDrawColor(renderer, &r, &g, &b, &a);\n"
          "    SDL_GetRenderDrawBlendMode(renderer, &blend);\n"
          "    SDL_RenderSetLogicalSize(renderer, 0, 0);\n"
          "    SDL_RenderSetViewport(renderer, NULL);\n"
          "    SDL_RenderSetScale(renderer, 1.0f, 1.0f);\n"
          "    SDL_RenderSetClipRect(renderer, NULL);\n"
          "    if (SDL_GetRendererOutputSize(renderer, &w, &h) == 0) {\n"
          "        g_bar_w = w;\n"
          "        g_bar_h = h;\n"
          "    }\n"
          "    if (g_bar_on && (Sint32)(now - g_bar_until) > 0) g_bar_on = 0;\n"
          "    if ((g_bar_on || hint) && w > 0 && h > 0) {\n"
          "        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);\n"
          "        rebax_bar_button(&bx, &by, &size);\n"
          "        bar = (w < h ? w : h) * 28 / 100;\n"
          "        if (g_bar_on) {\n"
          "            panel.x = w - bar;\n"
          "            panel.y = 0;\n"
          "            panel.w = bar;\n"
          "            panel.h = h;\n"
          "            SDL_SetRenderDrawColor(renderer, 18, 20, 28, 235);\n"
          "            SDL_RenderFillRect(renderer, &panel);\n"
          "            SDL_SetRenderDrawColor(renderer, 90, 100, 125, 255);\n"
          "            SDL_RenderDrawLine(renderer, w - bar, 0, w - bar, h);\n"
          "            panel.x = bx;\n"
          "            panel.y = by;\n"
          "            panel.w = size;\n"
          "            panel.h = size;\n"
          "            SDL_SetRenderDrawColor(renderer, 46, 112, 222, 255);\n"
          "            SDL_RenderFillRect(renderer, &panel);\n"
          "            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);\n"
          "            cx = bx + size / 2;\n"
          "            cy = by + size / 2;\n"
          "            len = size * 28 / 100;\n"
          "            thick = size / 14 < 3 ? 3 : size / 14;\n"
          "            rebax_bar_thick_line(renderer, cx - len, cy, cx + len, cy, thick);\n"
          "            rebax_bar_thick_line(renderer, cx - len, cy, cx - len / 4, cy - len * 3 / 4, thick);\n"
          "            rebax_bar_thick_line(renderer, cx - len, cy, cx - len / 4, cy + len * 3 / 4, thick);\n"
          "        } else {\n"
          "            panel.w = bar / 8 < 6 ? 6 : bar / 8;\n"
          "            panel.x = w - panel.w;\n"
          "            panel.h = size;\n"
          "            panel.y = by;\n"
          "            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 110);\n"
          "            SDL_RenderFillRect(renderer, &panel);\n"
          "        }\n"
          "    }\n"
          "    SDL_SetRenderDrawColor(renderer, r, g, b, a);\n"
          "    SDL_SetRenderDrawBlendMode(renderer, blend);\n"
          "    if (lw > 0 && lh > 0) {\n"
          "        SDL_RenderSetLogicalSize(renderer, lw, lh);\n"
          "    } else {\n"
          "        SDL_RenderSetViewport(renderer, &viewport);\n"
          "        SDL_RenderSetScale(renderer, sx, sy);\n"
          "    }\n"
          "    SDL_RenderSetClipRect(renderer, clipped ? &clip : NULL);\n"
          "}\n"
          "__attribute__((constructor)) static void rebax_bar_init(void) {\n"
          "    rebax_overlay_hook = rebax_bar_draw;\n"
          "}\n"
          "REBAX_RUN_EXPORT int rebax_run_main(void) {\n"
          "    static char name[] = \"game\";\n"
          "    char *argv[2] = { name, NULL };\n"
          "    SDL_SetHintWithPriority(SDL_HINT_VIDEODRIVER, \"dummy\", SDL_HINT_OVERRIDE);\n"
          "    SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, \"software\", SDL_HINT_OVERRIDE);\n"
          "    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_HIDAPI, \"0\", SDL_HINT_OVERRIDE);\n"
          "    SDL_SetHintWithPriority(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, \"0\", SDL_HINT_OVERRIDE);\n"
          "    SDL_SetMainReady();\n"
          "    if (g_frame_lock == NULL) g_frame_lock = SDL_CreateMutex();\n"
          "    rebax_overlay_hook = NULL;\n"
          "    rebax_present_hook = rebax_run_present;\n"
          "    SDL_LogSetOutputFunction(rebax_log_to_trace, NULL);\n"
          "    rebax_trace(\"game main begins\");\n"
          "    {\n"
          "        int code = SDL_main(1, argv);\n"
          "        rebax_trace(\"game main ended\");\n"
          "        return code;\n"
          "    }\n"
          "}\n"
          "REBAX_RUN_EXPORT int rebax_run_frame(const void **pixels, int *width, int *height, int *pitch) {\n"
          "    int ready, serial;\n"
          "    if (g_frame_lock == NULL) return 0;\n"
          "    SDL_LockMutex(g_frame_lock);\n"
          "    ready = g_frame_ready;\n"
          "    g_frame_reading = ready;\n"
          "    if (ready >= 0) {\n"
          "        *pixels = g_frames[ready];\n"
          "        *width = g_frame_w;\n"
          "        *height = g_frame_h;\n"
          "        *pitch = g_frame_pitch;\n"
          "    }\n"
          "    serial = g_frame_serial;\n"
          "    SDL_UnlockMutex(g_frame_lock);\n"
          "    return ready >= 0 ? serial : 0;\n"
          "}\n"
          "REBAX_RUN_EXPORT void rebax_run_input(int kind, int a, int b, int c) {\n"
          "    SDL_Event event;\n"
          "    SDL_Window *window = SDL_GetWindowFromID(1);\n"
          "    Uint32 id = window != NULL ? SDL_GetWindowID(window) : 0;\n"
          "    SDL_memset(&event, 0, sizeof(event));\n"
          "    if (kind == 1) {\n"
          "        event.type = SDL_MOUSEMOTION;\n"
          "        event.motion.windowID = id;\n"
          "        event.motion.state = (Uint32)g_run_buttons;\n"
          "        event.motion.x = a;\n"
          "        event.motion.y = b;\n"
          "        event.motion.xrel = a - g_run_x;\n"
          "        event.motion.yrel = b - g_run_y;\n"
          "        g_run_x = a;\n"
          "        g_run_y = b;\n"
          "    } else if (kind == 2 || kind == 3) {\n"
          "        event.type = kind == 2 ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;\n"
          "        event.button.windowID = id;\n"
          "        event.button.button = (Uint8)c;\n"
          "        event.button.state = kind == 2 ? SDL_PRESSED : SDL_RELEASED;\n"
          "        event.button.clicks = 1;\n"
          "        event.button.x = a;\n"
          "        event.button.y = b;\n"
          "        g_run_x = a;\n"
          "        g_run_y = b;\n"
          "        if (kind == 2) g_run_buttons |= SDL_BUTTON(c); else g_run_buttons &= ~SDL_BUTTON(c);\n"
          "    } else if (kind == 4) {\n"
          "        event.type = SDL_MOUSEWHEEL;\n"
          "        event.wheel.windowID = id;\n"
          "        event.wheel.y = a;\n"
          "        event.wheel.direction = SDL_MOUSEWHEEL_NORMAL;\n"
          "    } else if (kind == 5 || kind == 6) {\n"
          "        event.type = kind == 5 ? SDL_KEYDOWN : SDL_KEYUP;\n"
          "        event.key.windowID = id;\n"
          "        event.key.state = kind == 5 ? SDL_PRESSED : SDL_RELEASED;\n"
          "        event.key.keysym.scancode = (SDL_Scancode)a;\n"
          "        event.key.keysym.sym = SDL_GetKeyFromScancode((SDL_Scancode)a);\n"
          "    } else if (kind == 7) {\n"
          "        event.type = SDL_QUIT;\n"
          "    } else {\n"
          "        return;\n"
          "    }\n"
          "    SDL_PushEvent(&event);\n"
          "}\n"
          "#endif\n", file);
    if (fclose(file) != 0) {
        log_push("[modern] FAILED: could not create the run helper source.");
        return 0;
    }
    return 1;
}

static void prepare_export(void) {
    const project_settings_t *settings = current_project_get_settings();
    const modern_target_t *target = find_target(g_modern_target, &g_modern_target_index);
    g_modern_arch_index = modern_target_arch_index(target, g_modern_arch);
    if (settings == NULL || !current_project_is_open()) {
        log_push("[modern] FAILED: open a project before exporting.");
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    if (settings->type != PROJECT_TYPE_MODERN) {
        log_push("[modern] FAILED: the modern exporter only accepts projects whose project_type is modern.");
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    if (target == NULL || g_modern_arch_index < 0) {
        log_pushf("[modern] FAILED: unsupported target architecture: %s-%s.", g_modern_target, g_modern_arch);
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    if (!g_modern_run && (settings->platforms & target->project_flag) == 0) {
        log_pushf("[modern] FAILED: project.rebax does not enable the %s platform in its platforms field.", g_modern_target);
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    if (current_platform()->check_host != NULL && !current_platform()->check_host()) {
        log_push("[modern] FAILED: iOS export requires a macOS host with Apple platform tools and frameworks; this host cannot produce an iOS app.");
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    if (!set_compiler()) return;
    snprintf(g_modern_sdk_root, sizeof(g_modern_sdk_root), "%s/%s", rebax_sdks_dir(), platform_sdk_name(target, g_modern_arch_index));
    if (!rebax_fs_is_dir(g_modern_sdk_root)) {
        log_pushf("[modern] FAILED: the %s-%s SDK package is missing: %s. Install that architecture's SDK package.", g_modern_target, g_modern_arch, g_modern_sdk_root);
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    {
        char version_message[400];
        pkg_version_t version_state = package_version_check(g_modern_sdk_root, version_message, sizeof(version_message));
        if (version_state == PKG_VERSION_NEWER) log_pushf("[modern] WARNING: %s", version_message);
        if (version_state == PKG_VERSION_OLDER || version_state == PKG_VERSION_UNKNOWN) {
            log_pushf("[modern] FAILED: %s", version_message);
            g_modern_status = MODERN_EXPORT_FAILED;
            return;
        }
    }
    char sdk_part[MODERN_PATH_CAP];
    snprintf(sdk_part, sizeof(sdk_part), "%s/standard", g_modern_sdk_root);
    if (!rebax_fs_is_dir(sdk_part)) { log_pushf("[modern] FAILED: SDK prerequisite folder is missing: %s", sdk_part); g_modern_status = MODERN_EXPORT_FAILED; return; }
    snprintf(sdk_part, sizeof(sdk_part), "%s/runtime", g_modern_sdk_root);
    if (!rebax_fs_is_dir(sdk_part)) { log_pushf("[modern] FAILED: SDK prerequisite folder is missing: %s", sdk_part); g_modern_status = MODERN_EXPORT_FAILED; return; }
    snprintf(sdk_part, sizeof(sdk_part), "%s/graphics", g_modern_sdk_root);
    if (!rebax_fs_is_dir(sdk_part)) { log_pushf("[modern] FAILED: SDL2 graphics SDK folder is missing: %s", sdk_part); g_modern_status = MODERN_EXPORT_FAILED; return; }
    snprintf(sdk_part, sizeof(sdk_part), "%s/graphics/include/SDL2/SDL.h", g_modern_sdk_root);
    if (!modern_require_file(sdk_part, "SDL2 development header")) return;
    char old_workspace[MODERN_PATH_CAP];
    snprintf(old_workspace, sizeof(old_workspace), "%s/modern_export", rebax_temp_export_dir());
    snprintf(g_build_dir, sizeof(g_build_dir), "%s", old_workspace);
    if (!rebax_fs_remove_recursive(g_build_dir) || !rebax_fs_mkdir_p(g_build_dir)) {
        log_pushf("[modern] FAILED: cannot reset the temporary export workspace: %s", g_build_dir);
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    snprintf(g_modern_source_dir, sizeof(g_modern_source_dir), "%s/src", g_build_dir);
    if (!rebax_fs_mkdir_p(g_modern_source_dir)) {
        log_pushf("[modern] FAILED: cannot create temporary source directory: %s", g_modern_source_dir);
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    {
        char config_path[MODERN_PATH_CAP];
        const project_settings_t *project = current_project_get_settings();
        snprintf(config_path, sizeof(config_path), "%s/rebax_project_config.c", g_modern_source_dir);
        FILE *config = fopen(config_path, "w");
        if (config == NULL) {
            log_push("[modern] FAILED: could not create project display configuration.");
            g_modern_status = MODERN_EXPORT_FAILED;
            return;
        }
        write_project_config(config, project->display_width, project->display_height, project->game_name[0] ? project->game_name : project->name);
        fclose(config);
    }
    if (!configure_flags(target, g_modern_arch_index)) return;

    reset_shared_export_data();
    node_source_use("modern", g_modern_sdk_root);
    snprintf(g_nodes_src_dir, sizeof(g_nodes_src_dir), "%s/rebax/systems/nodes/src", g_modern_sdk_root);
    const char *project_root = current_project_get_path();
    log_pushf("[modern] preparing %s-%s export for %s (%s).", g_modern_target, g_modern_arch, g_modern_product_name, g_modern_release ? "Release" : "Debug");
    if (!write_scene_data(project_root)) {
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    if (!export_nodes_copy_matched(g_modern_source_dir)) {
        log_push("[modern] FAILED: one or more scene node types have no matching modern SDK source.");
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    if (!export_project_copy_sources(project_root, g_modern_source_dir)) {
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    export_native_discover(g_modern_source_dir, g_modern_sdk_root);
    if (!export_native_finish(g_modern_source_dir)) {
        log_push("[modern] FAILED: the project needs exactly one main function.");
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    if (current_platform()->prepare_sources != NULL && !current_platform()->prepare_sources()) {
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    if (g_modern_run && !write_run_entry()) {
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    if (!prepare_prebuilt()) {
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    memset(g_jobs, 0, sizeof(g_jobs));
    g_job_count = g_next_job = g_running_jobs = g_failed_jobs = 0;
    rebax_fs_walk_files(g_modern_source_dir, collect_source, NULL);
    if (g_modern_status == MODERN_EXPORT_FAILED) return;
    if (g_job_count == 0) {
        log_push("[modern] FAILED: there are no application sources to compile.");
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    current_platform()->link_output(g_modern_link_output, sizeof(g_modern_link_output));
    log_pushf("[modern] queued %d compiler jobs with up to %d parallel clang processes.", g_job_count, MODERN_MAX_ACTIVE);
    g_modern_status = MODERN_EXPORT_RUNNING;
}

static int start_next_jobs(void) {
    while (g_running_jobs < MODERN_MAX_ACTIVE && g_next_job < g_job_count) {
        modern_compile_job_t *job = &g_jobs[g_next_job++];
        if (!rebax_fs_mkdir_p(g_build_dir)) {
            log_pushf("[modern] FAILED: cannot create an object output directory for %s.", job->source);
            return 0;
        }
        if (!shell_step_start(&job->process, job->command)) {
            log_pushf("[modern] FAILED: could not start clang for %s; verify the compiler package and host execution permissions.", job->source);
            return 0;
        }
        job->started = 1;
        g_running_jobs++;
        log_pushf("[modern] clang started: %s", job->source);
    }
    return 1;
}

static void cancel_active_jobs(void) {
    for (int i = 0; i < g_job_count; i++) {
        if (g_jobs[i].started && !g_jobs[i].done) {
            shell_step_cancel(&g_jobs[i].process);
            g_jobs[i].done = 1;
        }
    }
    g_running_jobs = 0;
}

static void build_link_command(char *command, size_t cap) {
    command[0] = '\0';
    append_quoted(command, cap, g_modern_compiler);
    modern_appendf(command, cap, " %s", g_modern_link_pre);
    for (int i = 0; i < g_job_count; i++) {
        modern_appendf(command, cap, " ");
        append_quoted(command, cap, g_jobs[i].object);
    }
    for (int i = 0; i < g_prebuilt_objects_count; i++) {
        modern_appendf(command, cap, " ");
        append_quoted(command, cap, g_prebuilt_objects[i]);
    }
    for (int i = 0; i < g_extra_libs_count; i++) modern_appendf(command, cap, " %s", g_extra_libs[i]);
    modern_appendf(command, cap, " %s -o ", g_modern_link_post);
    append_quoted(command, cap, g_modern_link_output);
    modern_appendf(command, cap, " 2>&1");
}

static int run_link(void) {
    export_shell_step_t process;
    memset(&process, 0, sizeof(process));
    char command[MODERN_COMMAND_CAP];
    build_link_command(command, sizeof(command));
    log_pushf("[modern] linking target executable: %s", g_modern_link_output);
    export_trace("trace: starting clang linker");
    if (!shell_step_start(&process, command)) {
        log_push("[modern] FAILED: could not start clang linker; check compiler execution permissions.");
        return 0;
    }
    int ok = 0;
    while (shell_step_poll(&process, &ok)) { }
    if (!ok) {
        log_push("[modern] FAILED: clang linker exited unsuccessfully; compiler and linker diagnostics are shown above.");
        return 0;
    }
    if (!modern_is_regular_file(g_modern_link_output)) {
        log_pushf("[modern] FAILED: clang returned success but did not create the output: %s", g_modern_link_output);
        return 0;
    }
    log_push("[modern] clang link completed successfully.");
    return 1;
}

static int package_output(void) {
    return current_platform()->package();
}

int modern_export_start_multi(const char *name, int release, const char *output_dir,
                              const char *platform, const char *const *architectures, int count) {
    if (g_modern_status == MODERN_EXPORT_RUNNING) return 0;
    g_modern_run = g_run_request;
    g_run_request = 0;
    if (!g_modern_run) { g_modern_run_binary[0] = '\0'; g_modern_run_log[0] = '\0'; }
    log_reset();
    export_trace_begin();
    export_trace("trace: modern export operation started");
    g_modern_status = MODERN_EXPORT_RUNNING;
    g_modern_release = release;
    snprintf(g_modern_target, sizeof(g_modern_target), "%s", platform ? platform : "");
    g_modern_architecture_count = count > 0 && count <= 4 ? count : 1;
    for (int i = 0; i < g_modern_architecture_count; i++) snprintf(g_architectures[i], sizeof(g_architectures[i]), "%s", architectures && architectures[i] ? architectures[i] : "");
    g_modern_architecture_index = 0;
    snprintf(g_modern_arch, sizeof(g_modern_arch), "%s", g_architectures[0]);
    slugify(name ? name : "game", g_modern_product_name, sizeof(g_modern_product_name));
    snprintf(g_modern_output_dir, sizeof(g_modern_output_dir), "%s", output_dir ? output_dir : "");
    snprintf(g_modern_apk_stage, sizeof(g_modern_apk_stage), "%s/modern_apk_stage", rebax_temp_export_dir());
    log_pushf("[modern] export requested: %s-%s (%s).", g_modern_target, g_modern_arch, g_modern_product_name);
    if (g_modern_output_dir[0] == '\0') {
        log_push("[modern] FAILED: choose a non-empty output folder.");
        g_modern_status = MODERN_EXPORT_FAILED;
        return 1;
    }
    if (find_target(g_modern_target, NULL) == NULL) {
        log_pushf("[modern] FAILED: unknown target platform: %s.", g_modern_target);
        g_modern_status = MODERN_EXPORT_FAILED;
        return 1;
    }
    prepare_export();
    return 1;
}

int modern_export_start_run(const char *output_dir, const char *platform, const char *architecture, const char *run_log) {
    if (g_modern_status == MODERN_EXPORT_RUNNING) return 0;
    snprintf(g_modern_run_log, sizeof(g_modern_run_log), "%s", run_log ? run_log : "");
    g_run_request = 1;
    const char *architectures[1] = { architecture };
    int started = modern_export_start_multi("game", 0, output_dir, platform, architectures, 1);
    return started;
}

const char *modern_export_run_binary(void) { return g_modern_run_binary; }

void modern_export_release_run_files(void) {
    if (g_modern_run_binary[0] != '\0' && strncmp(g_modern_run_binary, g_build_dir, strlen(g_build_dir)) == 0) {
        rebax_fs_remove_recursive(g_build_dir);
        g_modern_run_binary[0] = '\0';
    }
}

int modern_export_start(const char *name, int release, const char *output_dir,
                        const char *platform, const char *architecture) {
    const char *architectures[1] = { architecture };
    return modern_export_start_multi(name, release, output_dir, platform, architectures, 1);
}

void modern_export_update(void) {
    if (g_modern_status != MODERN_EXPORT_RUNNING) return;
    if (g_next_job < g_job_count && !start_next_jobs()) {
        cancel_active_jobs();
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    int pending = 0;
    for (int i = 0; i < g_job_count; i++) {
        modern_compile_job_t *job = &g_jobs[i];
        if (!job->started || job->done) continue;
        int ok = 0;
        if (shell_step_poll(&job->process, &ok)) { pending++; continue; }
        job->done = 1;
        g_running_jobs--;
        if (!ok) {
            g_failed_jobs++;
            log_pushf("[modern] FAILED: clang compilation failed for %s (%s-%s); complete compiler output is shown above.", job->source, g_modern_target, g_modern_arch);
        } else {
            log_pushf("[modern] compiled: %s", job->source);
        }
    }
    if (g_failed_jobs > 0) {
        cancel_active_jobs();
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    if (g_next_job < g_job_count || pending > 0 || g_running_jobs > 0) return;
    if (!run_link()) {
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    if (!package_output()) {
        g_modern_status = MODERN_EXPORT_FAILED;
        return;
    }
    if (g_modern_architecture_index + 1 < g_modern_architecture_count) {
        g_modern_architecture_index++;
        snprintf(g_modern_arch, sizeof(g_modern_arch), "%s", g_architectures[g_modern_architecture_index]);
        prepare_export();
        return;
    }
    export_trace("trace: modern export completed");
    if (!g_modern_run || strncmp(g_modern_run_binary, g_build_dir, strlen(g_build_dir)) != 0) rebax_fs_remove_recursive(g_build_dir);
    rebax_fs_remove_recursive(g_modern_apk_stage);
    g_modern_status = MODERN_EXPORT_SUCCESS;
}

void modern_export_cancel(void) {
    if (g_modern_status == MODERN_EXPORT_RUNNING) {
        cancel_active_jobs();
        log_push("[modern] export cancelled by user.");
        export_trace("trace: modern export cancelled");
    }
    g_modern_status = MODERN_EXPORT_IDLE;
}

modern_export_status_t modern_export_get_status(void) {
    return g_modern_status;
}

const char *modern_export_current_architecture(void) { return g_modern_arch; }
int modern_export_architecture_index(void) { return g_modern_architecture_index; }
int modern_export_architecture_count(void) { return g_modern_architecture_count; }

int modern_diagnostics_prepare(const char *work_dir, const char *relative_source, int width, int height,
                               char *command, size_t command_cap, char *message, size_t message_cap) {
    static const char *const order[] = { "linux", "android", "windows", "macos" };
    if (g_modern_status == MODERN_EXPORT_RUNNING) { snprintf(message, message_cap, "busy"); return 0; }
    char sdk_part[MODERN_PATH_CAP], compiler[MODERN_PATH_CAP];
    const modern_target_t *target = NULL;
    int found = 0, saw_sdk = 0;
#if defined(_WIN32)
    const char *suffix = ".exe";
#else
    const char *suffix = "";
#endif
    for (size_t p = 0; p < sizeof(order) / sizeof(order[0]) && !found; p++) {
        int target_index = 0;
        target = find_target(order[p], &target_index);
        if (target == NULL) continue;
        for (int a = 0; a < target->arch_count && !found; a++) {
            snprintf(g_modern_target, sizeof(g_modern_target), "%s", order[p]);
            snprintf(g_modern_arch, sizeof(g_modern_arch), "%s", target->architectures[a]);
            g_modern_target_index = target_index;
            g_modern_arch_index = modern_target_arch_index(target, g_modern_arch);
            if (g_modern_arch_index < 0) continue;
            snprintf(g_modern_sdk_root, sizeof(g_modern_sdk_root), "%s/%s", rebax_sdks_dir(), platform_sdk_name(target, g_modern_arch_index));
            snprintf(sdk_part, sizeof(sdk_part), "%s/standard", g_modern_sdk_root);
            if (!rebax_fs_is_dir(g_modern_sdk_root) || !rebax_fs_is_dir(sdk_part)) continue;
            snprintf(sdk_part, sizeof(sdk_part), "%s/graphics/include/SDL2/SDL.h", g_modern_sdk_root);
            if (!modern_is_regular_file(sdk_part)) continue;
            saw_sdk = 1;
            snprintf(compiler, sizeof(compiler), "%s/%s-%s/clang/bin/clang%s", rebax_toolchains_dir(), g_modern_target, g_modern_arch, suffix);
            if (!modern_is_regular_file(compiler)) snprintf(compiler, sizeof(compiler), "%s/clang/bin/clang%s", rebax_toolchains_dir(), suffix);
            if (!modern_is_regular_file(compiler)) continue;
            found = 1;
        }
    }
    if (!found) { snprintf(message, message_cap, saw_sdk ? "compiler" : "sdk"); return 0; }
    snprintf(g_modern_compiler, sizeof(g_modern_compiler), "%s", compiler);
    g_modern_release = 0;
    snprintf(g_modern_source_dir, sizeof(g_modern_source_dir), "%s/src", work_dir);
    if (!rebax_fs_mkdir_p(g_modern_source_dir)) { snprintf(message, message_cap, "workspace"); return 0; }
    node_source_use("modern", g_modern_sdk_root);
    {
        char dst[MODERN_PATH_CAP];
        (void)width;
        (void)height;
        static const char *const headers[] = { "rebax.h", "rebax.hpp", "node_interface.h" };
        for (size_t i = 0; i < sizeof(headers) / sizeof(headers[0]); i++) {
            snprintf(dst, sizeof(dst), "%s/%s", g_modern_source_dir, headers[i]);
            if (!node_source_copy(headers[i], dst) && i == 0) { snprintf(message, message_cap, "sdk"); return 0; }
        }
    }
    g_extra_incs_count = 0;
    g_extra_libs_count = 0;
    g_used_types_count = 0;
    if (current_project_get_path() != NULL) {
        export_scenes_generate(current_project_get_path(), g_modern_source_dir);
        export_nodes_copy_headers(g_modern_source_dir);
    }
    export_native_discover(g_modern_source_dir, g_modern_sdk_root);
    if (!configure_flags(target, g_modern_arch_index)) { snprintf(message, message_cap, "sdk"); return 0; }
    {
        int is_cpp = strstr(relative_source, ".cpp") != NULL || strstr(relative_source, ".cc") != NULL || strstr(relative_source, ".cxx") != NULL;
        char source_path[MODERN_PATH_CAP];
        snprintf(source_path, sizeof(source_path), "%s/project/%s", g_modern_source_dir, relative_source);
        command[0] = '\0';
        append_quoted(command, command_cap, g_modern_compiler);
        modern_appendf(command, command_cap, " %s %s %s -fsyntax-only -fno-color-diagnostics -fno-caret-diagnostics -ferror-limit=60 ", is_cpp ? g_modern_cxx_flags : "", g_modern_compile_flags,
                       is_cpp ? "-x c++ -std=c++17 -fno-exceptions -fno-rtti" : "");
        append_quoted(command, command_cap, source_path);
        modern_appendf(command, command_cap, " 2>&1");
    }
    return 1;
}
