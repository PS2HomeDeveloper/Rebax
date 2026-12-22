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

#include "run/compiled/android_launch.h"

#include <stdio.h>
#include <string.h>

#if defined(__ANDROID__)
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <jni.h>
#include <SDL.h>
#include "filesystem/rebax_fs.h"

#define START_TIMEOUT_MS 20000u

static char g_run_dir[1024];
static unsigned g_launch_ticks;
static long g_log_offset;

static int file_exists(const char *name) {
    char path[1200];
    snprintf(path, sizeof(path), "%s/%s", g_run_dir, name);
    return rebax_fs_exists(path);
}

static int read_pid(void) {
    char path[1200];
    snprintf(path, sizeof(path), "%s/pid", g_run_dir);
    FILE *file = fopen(path, "r");
    if (file == NULL) return 0;
    int pid = 0;
    if (fscanf(file, "%d", &pid) != 1) pid = 0;
    fclose(file);
    return pid;
}

int android_game_supported(void) { return 1; }

int android_game_prepare(char *run_dir, size_t cap, char *error, size_t error_cap) {
    const char *internal = SDL_AndroidGetInternalStoragePath();
    if (internal == NULL) {
        snprintf(error, error_cap, "The device storage is not available");
        return 0;
    }
    snprintf(g_run_dir, sizeof(g_run_dir), "%s/run", internal);
    if (!rebax_fs_mkdir_p(g_run_dir)) {
        snprintf(error, error_cap, "Could not prepare the run folder");
        return 0;
    }
    char path[1200];
    const char *names[] = { "pid", "done", "output.log" };
    for (int i = 0; i < 3; i++) {
        snprintf(path, sizeof(path), "%s/%s", g_run_dir, names[i]);
        remove(path);
    }
    g_log_offset = 0;
    snprintf(run_dir, cap, "%s", g_run_dir);
    return 1;
}

static int check_exception(JNIEnv *env) {
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return 1;
    }
    return 0;
}

int android_game_launch(const char *library, int landscape, char *error, size_t error_cap) {
    error[0] = '\0';
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if (env == NULL || activity == NULL) {
        snprintf(error, error_cap, "The app window is not ready");
        return 0;
    }
    int ok = 0;
    jclass activity_class = (*env)->GetObjectClass(env, activity);
    jclass intent_class = (*env)->FindClass(env, "android/content/Intent");
    if (activity_class == NULL || intent_class == NULL || check_exception(env)) goto done;
    jmethodID get_package = (*env)->GetMethodID(env, activity_class, "getPackageName", "()Ljava/lang/String;");
    jmethodID start_activity = (*env)->GetMethodID(env, activity_class, "startActivity", "(Landroid/content/Intent;)V");
    jmethodID construct = (*env)->GetMethodID(env, intent_class, "<init>", "()V");
    jmethodID set_class_name = (*env)->GetMethodID(env, intent_class, "setClassName", "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;");
    jmethodID put_extra = (*env)->GetMethodID(env, intent_class, "putExtra", "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;");
    if (get_package == NULL || start_activity == NULL || construct == NULL || set_class_name == NULL || put_extra == NULL || check_exception(env)) goto done;
    jstring package_name = (jstring)(*env)->CallObjectMethod(env, activity, get_package);
    jobject intent = (*env)->NewObject(env, intent_class, construct);
    jstring class_name = (*env)->NewStringUTF(env, "org.rebax.game.GameRunActivity");
    jstring key_library = (*env)->NewStringUTF(env, "rebax_lib");
    jstring value_library = (*env)->NewStringUTF(env, library);
    jstring key_orientation = (*env)->NewStringUTF(env, "rebax_landscape");
    jstring value_orientation = (*env)->NewStringUTF(env, landscape ? "1" : "0");
    if (check_exception(env) || package_name == NULL || intent == NULL) goto done;
    (*env)->CallObjectMethod(env, intent, set_class_name, package_name, class_name);
    (*env)->CallObjectMethod(env, intent, put_extra, key_library, value_library);
    (*env)->CallObjectMethod(env, intent, put_extra, key_orientation, value_orientation);
    if (check_exception(env)) goto done;
    (*env)->CallVoidMethod(env, activity, start_activity, intent);
    if (check_exception(env)) {
        snprintf(error, error_cap, "The game window is missing from this app version. Update the Android SDK package and rebuild the editor");
        goto done;
    }
    g_launch_ticks = SDL_GetTicks();
    ok = 1;
done:
    if (!ok && error[0] == '\0') snprintf(error, error_cap, "Could not open the game window");
    if (activity_class != NULL) (*env)->DeleteLocalRef(env, activity_class);
    if (intent_class != NULL) (*env)->DeleteLocalRef(env, intent_class);
    (*env)->DeleteLocalRef(env, activity);
    return ok;
}

android_game_state_t android_game_state(void) {
    if (file_exists("done")) return ANDROID_GAME_ENDED;
    int pid = read_pid();
    if (pid > 0) {
        if (kill(pid, 0) == 0 || errno == EPERM) return ANDROID_GAME_RUNNING;
        return ANDROID_GAME_ENDED;
    }
    if (SDL_GetTicks() - g_launch_ticks < START_TIMEOUT_MS) return ANDROID_GAME_STARTING;
    return ANDROID_GAME_FAILED;
}

static size_t g_partial_length;
static Uint32 g_partial_ticks;

static int read_next_line(char *line, size_t cap, int final) {
    char path[1200];
    snprintf(path, sizeof(path), "%s/output.log", g_run_dir);
    FILE *file = fopen(path, "r");
    if (file == NULL) return 0;
    int got = 0;
    if (fseek(file, g_log_offset, SEEK_SET) == 0 && fgets(line, (int)cap, file) != NULL) {
        size_t length = strlen(line);
        int complete = length > 0 && line[length - 1] == '\n';
        if (!complete && length > 0) {
            if (length != g_partial_length) {
                g_partial_length = length;
                g_partial_ticks = SDL_GetTicks();
            } else if (final || SDL_GetTicks() - g_partial_ticks > 300) {
                complete = 1;
            }
        }
        if (complete) {
            while (length > 0 && (line[length - 1] == '\n' || line[length - 1] == '\r')) line[--length] = '\0';
            g_log_offset = ftell(file);
            g_partial_length = 0;
            got = 1;
        }
    }
    fclose(file);
    return got;
}

int android_game_read_line(char *line, size_t cap) { return read_next_line(line, cap, 0); }

int android_game_read_rest(char *line, size_t cap) {
    g_partial_length = 0;
    int got = read_next_line(line, cap, 1);
    if (!got) return 0;
    return 1;
}

void android_game_kill(void) {
    int pid = read_pid();
    if (pid > 0) kill(pid, SIGKILL);
}

#else

int android_game_supported(void) { return 0; }
int android_game_prepare(char *run_dir, size_t cap, char *error, size_t error_cap) {
    (void)run_dir;
    (void)cap;
    snprintf(error, error_cap, "Not available on this device");
    return 0;
}
int android_game_launch(const char *library, int landscape, char *error, size_t error_cap) {
    (void)library;
    (void)landscape;
    snprintf(error, error_cap, "Not available on this device");
    return 0;
}
android_game_state_t android_game_state(void) { return ANDROID_GAME_FAILED; }
int android_game_read_line(char *line, size_t cap) { (void)line; (void)cap; return 0; }
int android_game_read_rest(char *line, size_t cap) { (void)line; (void)cap; return 0; }
void android_game_kill(void) {}

#endif
