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

#ifndef REBAX_NODE_ELEMENT_H
#define REBAX_NODE_ELEMENT_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { unsigned char unused; } element_instance_t;

void element_init(void *self);
void element_update(void *self, float delta_time);
void element_draw(void *self);
void element_destroy(void *self);

#ifdef __cplusplus
}
#endif

#endif
