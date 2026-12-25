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

/* @EXPORT_LIBS: -lSDL2 -lm */
/* @EXPORT_INCLUDES: -I${REBAX_SDK_ROOT}/graphics/include */
#include <stddef.h>
#include <stdint.h>
#include <limits.h>
#include <math.h>
#include <SDL2/SDL.h>
#include "node_interface.h"
#include "sprite2d.h"
#include "engine_context.h"
#include "asset_image.h"
#include "rebax.h"



void sprite2d_init(void *self) {
    sprite2d_instance_t *instance = (sprite2d_instance_t *)self;
    instance->texture = NULL;
    instance->texture_loaded = 0;
    instance->load_failed = 0;
}

static void sprite2d_load_texture(sprite2d_instance_t *instance) {
    if (instance->texture_loaded || instance->load_failed || instance->image_path == NULL || instance->image_path[0] == '\0') return;
    SDL_Renderer *renderer = engine_context_get_renderer();
    if (renderer == NULL) return;
    instance->load_failed = 1;
    int width = 0, height = 0;
    unsigned char *pixels = asset_image_load(instance->image_path, &width, &height);
    if (pixels == NULL || width <= 0 || height <= 0) {
        asset_image_free(pixels);
        return;
    }
    SDL_Texture *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, width, height);
    if (texture == NULL) {
        SDL_Log("Rebax: could not create the texture: %s", SDL_GetError());
        asset_image_free(pixels);
        return;
    }
    if (SDL_UpdateTexture(texture, NULL, pixels, width * 4) != 0 ||
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND) != 0) {
        SDL_Log("Rebax: could not fill the texture: %s", SDL_GetError());
        SDL_DestroyTexture(texture);
        asset_image_free(pixels);
        return;
    }
    asset_image_free(pixels);
    instance->texture = texture;
    instance->texture_loaded = 1;
    instance->load_failed = 0;
}

void sprite2d_update(void *self, float delta_time) {
    (void)self;
    (void)delta_time;
}

void sprite2d_draw(void *self) {
    sprite2d_instance_t *instance = (sprite2d_instance_t *)self;
    if (!instance->visible) return;
    sprite2d_load_texture(instance);
    SDL_Renderer *renderer = engine_context_get_renderer();
    if (renderer == NULL) return;
    if (!instance->texture_loaded) return;
    int width = 0, height = 0;
    if (SDL_QueryTexture(instance->texture, NULL, NULL, &width, &height) != 0 || width <= 0 || height <= 0) return;
    float camera_x, camera_y, zoom;
    rebax_camera2d_get(&camera_x, &camera_y, &zoom);
    float scale_x = engine_context_scale_x();
    float scale_y = engine_context_scale_y();
    float center_x = (float)engine_context_reference_width() * 0.5f;
    float center_y = (float)engine_context_reference_height() * 0.5f;
    float draw_scale_x = instance->scale_x * zoom;
    float draw_scale_y = instance->scale_y * zoom;
    int flip = SDL_FLIP_NONE;
    if (draw_scale_x < 0.0f) { draw_scale_x = -draw_scale_x; flip ^= SDL_FLIP_HORIZONTAL; }
    if (draw_scale_y < 0.0f) { draw_scale_y = -draw_scale_y; flip ^= SDL_FLIP_VERTICAL; }
    if (instance->flip_x) flip ^= SDL_FLIP_HORIZONTAL;
    if (instance->flip_y) flip ^= SDL_FLIP_VERTICAL;
    float draw_width = (float)width * draw_scale_x * scale_x;
    float draw_height = (float)height * draw_scale_y * scale_y;
    if (draw_width <= 0.0f || draw_height <= 0.0f) return;
    SDL_FRect destination = {
        (center_x + (instance->position_x - camera_x) * zoom) * scale_x - draw_width * 0.5f,
        (center_y + (instance->position_y - camera_y) * zoom) * scale_y - draw_height * 0.5f,
        draw_width,
        draw_height
    };
    SDL_SetTextureColorMod(instance->texture, (Uint8)((instance->tint >> 16) & 255), (Uint8)((instance->tint >> 8) & 255), (Uint8)(instance->tint & 255));
    double degrees = (double)instance->rotation * (180.0 / 3.14159265358979323846);
    SDL_RenderCopyExF(renderer, instance->texture, NULL, &destination, degrees, NULL, (SDL_RendererFlip)flip);
}

void sprite2d_destroy(void *self) {
    sprite2d_instance_t *instance = (sprite2d_instance_t *)self;
    if (instance->texture != NULL) SDL_DestroyTexture(instance->texture);
    instance->texture = NULL;
    instance->texture_loaded = 0;
}

static const node_property_t sprite2d_properties[] = {
    { "Position X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Position Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Rotation", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_ANGLE, NULL, "Transform", 1 },
    { "Scale X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Scale Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Image Path", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 1, NODE_PROPERTY_KIND_DEFAULT, NULL, "Image", 0 },
    { "Raw Width", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Raw Image", 4 },
    { "Raw Height", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Raw Image", 4 },
    { "Raw Format", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Raw Image", 4 },
    { "Tint", NODE_PROPERTY_TYPE_INT, { .i = 16777215 }, 0, NODE_PROPERTY_KIND_COLOR, NULL, "Image", 0 },
    { "Flip X", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_BOOL, NULL, "Image", 0 },
    { "Flip Y", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_BOOL, NULL, "Image", 0 },
    { "Visible", NODE_PROPERTY_TYPE_INT, { .i = 1 }, 0, NODE_PROPERTY_KIND_BOOL, NULL, "Appearance", 2 }
};
static const size_t sprite2d_offsets[] = {
    offsetof(sprite2d_instance_t, position_x), offsetof(sprite2d_instance_t, position_y),
    offsetof(sprite2d_instance_t, rotation), offsetof(sprite2d_instance_t, scale_x),
    offsetof(sprite2d_instance_t, scale_y), offsetof(sprite2d_instance_t, image_path),
    offsetof(sprite2d_instance_t, raw_width), offsetof(sprite2d_instance_t, raw_height),
    offsetof(sprite2d_instance_t, raw_format),
    offsetof(sprite2d_instance_t, tint),
    offsetof(sprite2d_instance_t, flip_x),
    offsetof(sprite2d_instance_t, flip_y),
    offsetof(sprite2d_instance_t, visible)
};
const node_interface_t sprite2d_interface = {
    sprite2d_init, sprite2d_update, sprite2d_draw, sprite2d_destroy,
    sprite2d_properties, (int)(sizeof(sprite2d_properties) / sizeof(sprite2d_properties[0])),
    sizeof(sprite2d_instance_t), sprite2d_offsets
};
/* @NODE type=NODE_TYPE_SPRITE_2D name=Sprite2D icon=sprite2d properties=sprite2d_properties */
