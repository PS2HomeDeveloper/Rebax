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
 * Licensed under the MIT License.
 * See the LICENSE file for details.
 */

#ifndef REBAX_TEXTURE_H
#define REBAX_TEXTURE_H

#include "ps1_tim.h"

#ifdef __cplusplus
extern "C" {
#endif

const ps1_tim_image_t *rebax_texture_get(const char *path);

#ifdef __cplusplus
}
#endif

#endif
