/*
 *  ____  _____ ____    _    __  __
 * |  _ \| ____| __ )  / \   \ \/ /
 * | |_) | _| | _ \ / _ \   \  /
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

#include "run/compiled/android_embed.h"
#include "run/compiled/run_trace.h"

#include <stdio.h>
#include <string.h>

#if defined(__ANDROID__)
#include <dlfcn.h>
#include <pthread.h>
#include <stdatomic.h>
#include <unistd.h>
#include <jni.h>
#include <SDL.h>
#include "filesystem/rebax_fs.h"
#include <stdlib.h>

#define STOP_WAIT_MS 1200
#define MAX_CRASHES 2

typedef int (*run_main_fn)(void);
typedef int (*run_frame_fn)(const void **, int *, int *, int *);
typedef void (*run_input_fn)(int, int, int, int);
typedef jint (*jni_onload_fn)(JavaVM *, void *);
typedef jint (*setup_fn)(JNIEnv *, jclass);

static run_main_fn g_main;
static run_frame_fn g_frame;
static run_input_fn g_input;
static pthread_t g_thread;
static atomic_int g_state;
static atomic_int g_code;
static int g_active;
static int g_saved_out = -1;
static int g_saved_err = -1;
static char g_dir[1024];
static int g_crashed_before;

static const char g_build_stamp[] = __DATE__ " " __TIME__;

static void path_of(char *out, size_t cap, const char *name) {
    snprintf(out, cap, "%s/%s", g_dir, name);
}

static int read_strikes(void) {
    char path[1200];
    path_of(path, sizeof(path), "embedded.strikes");
    FILE *file = fopen(path, "r");
    int value = 0;
    if (file == NULL) return 0;
    if (fscanf(file, "%d", &value) != 1) value = 0;
    fclose(file);
    return value;
}

static void write_strikes(int value) {
    char path[1200];
    path_of(path, sizeof(path), "embedded.strikes");
    if (value <= 0) {
        remove(path);
        return;
    }
    FILE *file = fopen(path, "w");
    if (file == NULL) return;
    fprintf(file, "%d\n", value);
    fclose(file);
}

int android_embed_available(const char *run_dir) {
    char path[1200];
    char stamp[96] = "";
    FILE *file;
    snprintf(g_dir, sizeof(g_dir), "%s", run_dir);
    path_of(path, sizeof(path), "embedded.build");
    file = fopen(path, "r");
    if (file != NULL) {
        if (fgets(stamp, sizeof(stamp), file) == NULL) stamp[0] = '\0';
        fclose(file);
    }
    stamp[strcspn(stamp, "\r\n")] = '\0';
    if (strcmp(stamp, g_build_stamp) != 0) {
        char marker_path[1200];
        path_of(marker_path, sizeof(marker_path), "embedded.running");
        remove(marker_path);
        write_strikes(0);
        file = fopen(path, "w");
        if (file != NULL) {
            fprintf(file, "%s\n", g_build_stamp);
            fclose(file);
        }
    }
    path_of(path, sizeof(path), "embedded.running");
    if (rebax_fs_exists(path)) {
        remove(path);
        write_strikes(read_strikes() + 1);
        g_crashed_before = 1;
    }
    return read_strikes() < MAX_CRASHES;
}

int android_embed_take_crash_note(void) {
    int value = g_crashed_before;
    g_crashed_before = 0;
    return value;
}

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved);

static void restore_streams(void) {
    fflush(stdout);
    fflush(stderr);
    if (g_saved_out >= 0) {
        dup2(g_saved_out, 1);
        close(g_saved_out);
        g_saved_out = -1;
    }
    if (g_saved_err >= 0) {
        dup2(g_saved_err, 2);
        close(g_saved_err);
        g_saved_err = -1;
    }
}

static void *game_thread(void *arg) {
    int code;
    (void)arg;
    run_trace("game thread: main starts");
    code = g_main();
    run_trace("game thread: main returned %d", code);
    atomic_store(&g_code, code);
    atomic_store(&g_state, 2);
    return NULL;
}

static void call_setup(void *handle, JNIEnv *env, const char *symbol, const char *class_name) {
    setup_fn setup = (setup_fn)dlsym(handle, symbol);
    jclass cls;
    if (setup == NULL) return;
    cls = (*env)->FindClass(env, class_name);
    if (cls == NULL) {
        (*env)->ExceptionClear(env);
        return;
    }
    setup(env, cls);
    (*env)->DeleteLocalRef(env, cls);
}

int android_embed_start(const char *library, const char *run_dir, char *error, size_t error_cap) {
    char marker[1200];
    void *handle;
    JNIEnv *env;
    JavaVM *vm = NULL;
    jni_onload_fn on_load;
    pthread_attr_t attr;
    error[0] = '\0';
    if (g_active) {
        snprintf(error, error_cap, "A game is already running");
        return 0;
    }
    snprintf(g_dir, sizeof(g_dir), "%s", run_dir);
    env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    if (env == NULL || (*env)->GetJavaVM(env, &vm) != 0 || vm == NULL) {
        snprintf(error, error_cap, "The app window is not ready");
        return 0;
    }
    path_of(marker, sizeof(marker), "embedded.running");
    {
        FILE *file = fopen(marker, "w");
        if (file != NULL) {
            fputs("1\n", file);
            fclose(file);
        }
    }
    fflush(stdout);
    fflush(stderr);
    g_saved_out = dup(1);
    g_saved_err = dup(2);
    run_trace("embed start: %s", library);
    handle = dlopen(library, RTLD_NOW | RTLD_LOCAL);
    {
        const char *load_error = handle != NULL ? NULL : dlerror();
        run_trace("dlopen: %s", handle != NULL ? "ok" : (load_error != NULL ? load_error : "failed"));
        if (handle == NULL) snprintf(error, error_cap, "Could not load the game: %s", load_error != NULL ? load_error : "unknown error");
    }
    if (handle == NULL) {
        goto fail;
    }
    g_main = (run_main_fn)dlsym(handle, "rebax_run_main");
    g_frame = (run_frame_fn)dlsym(handle, "rebax_run_frame");
    g_input = (run_input_fn)dlsym(handle, "rebax_run_input");
    if (g_main == NULL || g_frame == NULL || g_input == NULL) {
        snprintf(error, error_cap, "The game was built without in-window support");
        goto fail;
    }
    on_load = (jni_onload_fn)dlsym(handle, "JNI_OnLoad");
    if (on_load != NULL) on_load(vm, NULL);
    call_setup(handle, env, "Java_org_libsdl_app_SDLActivity_nativeSetupJNI", "org/libsdl/app/SDLActivity");
    call_setup(handle, env, "Java_org_libsdl_app_SDLControllerManager_nativeSetupJNI", "org/libsdl/app/SDLControllerManager");
    call_setup(handle, env, "Java_org_libsdl_app_SDLAudioManager_nativeSetupJNI", "org/libsdl/app/SDLAudioManager");
    JNI_OnLoad(vm, NULL);
    atomic_store(&g_state, 1);
    atomic_store(&g_code, 0);
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 8u * 1024u * 1024u);
    if (pthread_create(&g_thread, &attr, game_thread, NULL) != 0) {
        pthread_attr_destroy(&attr);
        atomic_store(&g_state, 0);
        snprintf(error, error_cap, "Could not start the game");
        goto fail;
    }
    pthread_attr_destroy(&attr);
    g_active = 1;
    run_trace("game thread started");
    return 1;
fail:
    restore_streams();
    remove(marker);
    g_main = NULL;
    g_frame = NULL;
    g_input = NULL;
    return 0;
}

int android_embed_finished(int *exit_code) {
    if (!g_active) return 1;
    if (atomic_load(&g_state) != 2) return 0;
    if (exit_code != NULL) *exit_code = atomic_load(&g_code);
    return 1;
}

static void finish_cleanup(int joined) {
    char marker[1200];
    if (joined) pthread_join(g_thread, NULL);
    else pthread_detach(g_thread);
    restore_streams();
    path_of(marker, sizeof(marker), "embedded.running");
    remove(marker);
    write_strikes(0);
    g_main = NULL;
    g_frame = NULL;
    g_input = NULL;
    g_active = 0;
}

void android_embed_stop(void) {
    int waited = 0;
    if (!g_active) return;
    run_trace("embed stop requested (state %d)", atomic_load(&g_state));
    if (atomic_load(&g_state) != 2 && g_input != NULL) g_input(EMBED_INPUT_QUIT, 0, 0, 0);
    while (atomic_load(&g_state) != 2 && waited < STOP_WAIT_MS) {
        SDL_Delay(10);
        waited += 10;
    }
    finish_cleanup(atomic_load(&g_state) == 2);
}

int android_embed_frame(const void **pixels, int *width, int *height, int *pitch) {
    int serial;
    static int polls, last_serial;
    if (!g_active || g_frame == NULL || atomic_load(&g_state) != 1) return 0;
    serial = g_frame(pixels, width, height, pitch);
    if (++polls == 1 || polls % 300 == 0) run_trace("frame poll %d: serial %d (%s)", polls, serial, serial != 0 ? "frames arrive" : "no frame yet");
    if (serial != 0 && last_serial == 0) {
        long lit = 0;
        const unsigned char *bytes = (const unsigned char *)*pixels;
        for (int y = 0; y < *height; y += 8) for (int x = 0; x < *width; x += 8) if (bytes[(size_t)y * (size_t)*pitch + (size_t)x * 4] != 0 || bytes[(size_t)y * (size_t)*pitch + (size_t)x * 4 + 1] != 0 || bytes[(size_t)y * (size_t)*pitch + (size_t)x * 4 + 2] != 0) lit++;
        run_trace("first frame: %dx%d, lit samples %ld", *width, *height, lit);
    }
    last_serial = serial;
    return serial;
}

void android_embed_input(int kind, int a, int b, int c) {
    if (!g_active || g_input == NULL || atomic_load(&g_state) != 1) return;
    g_input(kind, a, b, c);
}

#else

int android_embed_available(const char *run_dir) { (void)run_dir; return 0; }
int android_embed_take_crash_note(void) { return 0; }
int android_embed_start(const char *library, const char *run_dir, char *error, size_t error_cap) {
    (void)library;
    (void)run_dir;
    snprintf(error, error_cap, "Not available on this device");
    return 0;
}
int android_embed_finished(int *exit_code) { (void)exit_code; return 1; }
void android_embed_stop(void) {}
int android_embed_frame(const void **pixels, int *width, int *height, int *pitch) {
    (void)pixels;
    (void)width;
    (void)height;
    (void)pitch;
    return 0;
}
void android_embed_input(int kind, int a, int b, int c) {
    (void)kind;
    (void)a;
    (void)b;
    (void)c;
}

#endif
