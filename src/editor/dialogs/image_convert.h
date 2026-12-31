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

#ifndef IMAGE_CONVERT_DIALOG_H
#define IMAGE_CONVERT_DIALOG_H

void image_convert_dialog_open(const char *path);
int image_convert_dialog_is_open(void);
void image_convert_dialog_update(int window_w, int window_h);
void image_convert_dialog_draw(int window_w, int window_h);
void image_convert_dialog_shutdown(void);

#endif
