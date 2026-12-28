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

#include <malloc.h>
#include <string.h>
#include <gsKit.h>
#include "rebax_texture.h"
#include "engine_context.h"
#include "embedded_images.h"

extern int gsKit_texture_finish(GSGLOBAL *gsGlobal, GSTEXTURE *Texture);

#define REBAX_TEXTURE_SLOTS 32

typedef struct {
    const char *path;
    int failed;
    GSTEXTURE texture;
} texture_slot_t;

static texture_slot_t g_slots[REBAX_TEXTURE_SLOTS];

static GSTEXTURE *upload(texture_slot_t *slot, const embedded_image_t *image) {
    GSTEXTURE *texture = &slot->texture;
    unsigned int bytes;
    memset(texture, 0, sizeof(*texture));
    texture->Width = image->width;
    texture->Height = image->height;
    texture->PSM = GS_PSM_CT32;
    texture->Filter = GS_FILTER_LINEAR;
    bytes = gsKit_texture_size_ee(texture->Width, texture->Height, texture->PSM);
    texture->Mem = memalign(128, bytes);
    if (texture->Mem == NULL) return NULL;
    memcpy(texture->Mem, image->data, bytes);
    if (gsKit_texture_finish(engine_get_gs_global(), texture) != 0) return NULL;
    return texture;
}

GSTEXTURE *rebax_texture_get(const char *path) {
    const embedded_image_t *image;
    texture_slot_t *slot = NULL;
    int i;
    if (path == NULL || path[0] == '\0') return NULL;
    for (i = 0; i < REBAX_TEXTURE_SLOTS; i++) {
        if (g_slots[i].path == NULL) { if (slot == NULL) slot = &g_slots[i]; continue; }
        if (strcmp(g_slots[i].path, path) == 0) return g_slots[i].failed ? NULL : &g_slots[i].texture;
    }
    if (slot == NULL) return NULL;
    image = embedded_image_find(path);
    if (image == NULL) return NULL;
    slot->path = image->path;
    slot->failed = upload(slot, image) == NULL;
    return slot->failed ? NULL : &slot->texture;
}
