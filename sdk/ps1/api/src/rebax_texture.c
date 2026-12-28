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

#include <string.h>
#include "rebax_texture.h"
#include "embedded_images.h"

#define REBAX_TEXTURE_SLOTS 32

typedef struct {
    const char *path;
    int failed;
    ps1_tim_image_t tim;
} texture_slot_t;

static texture_slot_t g_slots[REBAX_TEXTURE_SLOTS];

const ps1_tim_image_t *rebax_texture_get(const char *path) {
    const embedded_image_t *image;
    texture_slot_t *slot = NULL;
    int i;
    if (path == NULL || path[0] == '\0') return NULL;
    for (i = 0; i < REBAX_TEXTURE_SLOTS; i++) {
        if (g_slots[i].path == NULL) { if (slot == NULL) slot = &g_slots[i]; continue; }
        if (strcmp(g_slots[i].path, path) == 0) return g_slots[i].failed ? NULL : &g_slots[i].tim;
    }
    if (slot == NULL) return NULL;
    image = embedded_image_find(path);
    if (image == NULL || image->data == NULL || image->data_size == 0) return NULL;
    slot->path = image->path;
    slot->failed = !ps1_tim_upload(image->data, image->data_size, &slot->tim);
    return slot->failed ? NULL : &slot->tim;
}
