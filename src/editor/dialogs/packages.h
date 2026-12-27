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

#ifndef PACKAGES_DIALOG_H
#define PACKAGES_DIALOG_H

void packages_dialog_open(void);
int packages_dialog_is_open(void);
void packages_dialog_update(int window_w, int window_h);
void packages_dialog_draw(int window_w, int window_h);
void packages_setup_open(int platform);
int packages_setup_is_open(void);
void packages_dialog_shutdown(void);

#endif
