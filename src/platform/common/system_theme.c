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

#include "platform/common/system_theme.h"

#if defined(__ANDROID__) && defined(__has_include)
#if __has_include(<jni.h>)
#define REBAX_ANDROID_JNI 1
#endif
#endif

#if defined(REBAX_ANDROID_JNI)

#include <jni.h>
#include <SDL.h>

int system_theme_prefers_dark(void) {
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    int result = -1;
    if (env == NULL || activity == NULL) return -1;
    {
        jclass activity_class = (*env)->GetObjectClass(env, activity);
        jmethodID get_resources = (*env)->GetMethodID(env, activity_class, "getResources", "()Landroid/content/res/Resources;");
        jobject resources = get_resources != NULL ? (*env)->CallObjectMethod(env, activity, get_resources) : NULL;
        if (resources != NULL) {
            jclass resources_class = (*env)->GetObjectClass(env, resources);
            jmethodID get_config = (*env)->GetMethodID(env, resources_class, "getConfiguration", "()Landroid/content/res/Configuration;");
            jobject config = get_config != NULL ? (*env)->CallObjectMethod(env, resources, get_config) : NULL;
            if (config != NULL) {
                jclass config_class = (*env)->GetObjectClass(env, config);
                jfieldID ui_mode = (*env)->GetFieldID(env, config_class, "uiMode", "I");
                if (ui_mode != NULL) {
                    int mode = (int)(*env)->GetIntField(env, config, ui_mode) & 0x30;
                    if (mode == 0x20) result = 1;
                    else if (mode == 0x10) result = 0;
                }
                (*env)->DeleteLocalRef(env, config_class);
                (*env)->DeleteLocalRef(env, config);
            }
            (*env)->DeleteLocalRef(env, resources_class);
            (*env)->DeleteLocalRef(env, resources);
        }
        (*env)->DeleteLocalRef(env, activity_class);
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->DeleteLocalRef(env, activity);
    return result;
}

#elif defined(_WIN32)

#include <windows.h>

typedef LONG (WINAPI *reg_get_value_fn)(HKEY, LPCSTR, LPCSTR, DWORD, LPDWORD, PVOID, LPDWORD);

int system_theme_prefers_dark(void) {
    HMODULE lib = LoadLibraryA("advapi32.dll");
    reg_get_value_fn get_value;
    DWORD value = 1;
    DWORD size = sizeof(value);
    int result = -1;
    if (lib == NULL) return -1;
    get_value = (reg_get_value_fn)(void *)GetProcAddress(lib, "RegGetValueA");
    if (get_value != NULL &&
        get_value(HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                  "AppsUseLightTheme", 0x10, NULL, &value, &size) == ERROR_SUCCESS) {
        result = value == 0 ? 1 : 0;
    }
    FreeLibrary(lib);
    return result;
}

#elif defined(__APPLE__)

#include <TargetConditionals.h>

#if TARGET_OS_OSX

#include <stdio.h>
#include <string.h>

int system_theme_prefers_dark(void) {
    char line[64] = {0};
    FILE *pipe = popen("defaults read -g AppleInterfaceStyle 2>/dev/null", "r");
    if (pipe == NULL) return -1;
    if (fgets(line, sizeof(line), pipe) == NULL) line[0] = '\0';
    pclose(pipe);
    return strncmp(line, "Dark", 4) == 0 ? 1 : 0;
}

#else

int system_theme_prefers_dark(void) { return -1; }

#endif

#else

int system_theme_prefers_dark(void) { return -1; }

#endif
