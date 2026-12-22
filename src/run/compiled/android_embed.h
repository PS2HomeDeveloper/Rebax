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

#ifndef ANDROID_EMBED_H
#define ANDROID_EMBED_H

#include <stddef.h>

enum {
    EMBED_INPUT_MOVE = 1,
    EMBED_INPUT_BUTTON_DOWN = 2,
    EMBED_INPUT_BUTTON_UP = 3,
    EMBED_INPUT_WHEEL = 4,
    EMBED_INPUT_KEY_DOWN = 5,
    EMBED_INPUT_KEY_UP = 6,
    EMBED_INPUT_QUIT = 7
};

int android_embed_available(const char *run_dir);
int android_embed_take_crash_note(void);
int android_embed_start(const char *library, const char *run_dir, char *error, size_t error_cap);
int android_embed_finished(int *exit_code);
void android_embed_stop(void);
/* returns the number of the latest finished frame, or 0 when there is none yet */
int android_embed_frame(const void **pixels, int *width, int *height, int *pitch);
void android_embed_input(int kind, int a, int b, int c);

#endif
