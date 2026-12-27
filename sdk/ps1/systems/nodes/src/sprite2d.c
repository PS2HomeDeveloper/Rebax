/*
 *  ____  _____ ____    _    __  __
 * |  _ \| ____| __ )  / \   \ \/ /
 * | |_) |  _| |  _ \ / _ \   \  /
 * |  _ <| |___| |_) / ___ \  /  \
 * |_| \_\_____|____/_/   \_\/ /_\
 *
 * Rebax Engine
 * Copyright (c) 2026 PS2HomeDeveloper
 *
 * Licensed under the MIT License.
 * See the LICENSE file for details.
 */
#include <stddef.h>
#include <string.h>
#include "node_interface.h"
#include "sprite2d.h"
#include "rebax.h"
#include "rebax_sprite2d.h"
#include "engine_context.h"
#include "embedded_images.h"
#include "ps1_tim.h"



void sprite2d_init(void *self) {
    sprite2d_instance_t *instance = (sprite2d_instance_t *)self;
    memset(&instance->tim, 0, sizeof(instance->tim));
    instance->loaded = 0;
}

void sprite2d_update(void *self, float delta_time) {
    (void)self;
    (void)delta_time;
}

static void sprite2d_load(sprite2d_instance_t *instance) {
    const embedded_image_t *image;
    if (instance->loaded || instance->image_path == NULL || instance->image_path[0] == '\0') return;
    image = embedded_image_find(instance->image_path);
    if (image != NULL && image->data != NULL && image->data_size != 0)
        instance->loaded = ps1_tim_upload(image->data, image->data_size, &instance->tim);
}

void sprite2d_draw(void *self) {
    sprite2d_instance_t *instance = (sprite2d_instance_t *)self;
    ps1_engine_context_t *context = ps1_engine_context();
    float camera_x, camera_y, zoom;
    float scale_x, scale_y;
    int flip_x, flip_y, red, green, blue;
    if (!instance->visible) return;
    rebax_camera2d_get(&camera_x, &camera_y, &zoom);
    scale_x = instance->scale_x * zoom;
    scale_y = instance->scale_y * zoom;
    flip_x = instance->flip_x;
    flip_y = instance->flip_y;
    if (scale_x < 0.0f) { scale_x = -scale_x; flip_x = !flip_x; }
    if (scale_y < 0.0f) { scale_y = -scale_y; flip_y = !flip_y; }
    red = (((instance->tint >> 16) & 255) * 128) / 255;
    green = (((instance->tint >> 8) & 255) * 128) / 255;
    blue = ((instance->tint & 255) * 128) / 255;
    sprite2d_load(instance);
    if (instance->opacity <= 0.0f) return;
    {
        int source[4];
        int image_width = instance->loaded ? instance->tim.width : (instance->raw_width > 0 ? instance->raw_width : 16);
        int image_height = instance->loaded ? instance->tim.height : (instance->raw_height > 0 ? instance->raw_height : 16);
        int width, height, draw_width, draw_height, x0, y0, left, top;
        sprite2d_source_rect(image_width, image_height, instance->region_enabled, instance->region_x, instance->region_y,
                             instance->region_width, instance->region_height, instance->frames_horizontal,
                             instance->frames_vertical, instance->frames_current, source);
        width = source[2];
        height = source[3];
        draw_width = (int)((instance->size_width > 0.0f ? instance->size_width : (float)width) * scale_x);
        draw_height = (int)((instance->size_height > 0.0f ? instance->size_height : (float)height) * scale_y);
        left = (instance->offset_centered ? -draw_width / 2 : 0) + (int)(instance->offset_x * scale_x);
        top = (instance->offset_centered ? -draw_height / 2 : 0) + (int)(instance->offset_y * scale_y);
        x0 = (int)((float)(context->width / 2) + (instance->position_x - camera_x) * zoom) + left;
        y0 = (int)((float)(context->height / 2) + (instance->position_y - camera_y) * zoom) + top;
        if (draw_width <= 0 || draw_height <= 0) return;
        if (instance->loaded) {
            DR_TPAGE *page = (DR_TPAGE *)ps1_engine_primitive(context, 1, sizeof(DR_TPAGE));
            if (page == NULL) return;
            setDrawTPage(page, 0, 0, getTPage(instance->tim.mode, 0, instance->tim.image.x, instance->tim.image.y));
            if (draw_width == width && draw_height == height && !flip_x && !flip_y && width <= 255 && height <= 255 && source[0] <= 255) {
                SPRT *sprite = (SPRT *)ps1_engine_primitive(context, 1, sizeof(SPRT));
                if (sprite == NULL) return;
                setSprt(sprite);
                setXY0(sprite, x0, y0);
                setWH(sprite, width, height);
                setUV0(sprite, source[0], instance->tim.v + source[1]);
                setRGB0(sprite, red, green, blue);
                if (instance->tim.has_clut) setClut(sprite, instance->tim.clut.x, instance->tim.clut.y);
            } else {
                POLY_FT4 *quad = (POLY_FT4 *)ps1_engine_primitive(context, 1, sizeof(POLY_FT4));
                int u_left = source[0] + (flip_x ? width - 1 : 0), u_right = source[0] + (flip_x ? 0 : width - 1);
                int v_top = instance->tim.v + source[1] + (flip_y ? height - 1 : 0), v_bottom = instance->tim.v + source[1] + (flip_y ? 0 : height - 1);
                if (quad == NULL) return;
                setPolyFT4(quad);
                setXY4(quad, x0, y0, x0 + draw_width, y0, x0, y0 + draw_height, x0 + draw_width, y0 + draw_height);
                setUV4(quad, u_left, v_top, u_right, v_top, u_left, v_bottom, u_right, v_bottom);
                setRGB0(quad, red, green, blue);
                quad->tpage = getTPage(instance->tim.mode, 0, instance->tim.image.x, instance->tim.image.y);
                if (instance->tim.has_clut) setClut(quad, instance->tim.clut.x, instance->tim.clut.y);
                else quad->clut = 0;
            }
            return;
        }
        {
            TILE *tile = (TILE *)ps1_engine_primitive(context, 1, sizeof(TILE));
            if (tile == NULL) return;
            setTile(tile);
            setXY0(tile, x0, y0);
            setWH(tile, draw_width, draw_height);
            setRGB0(tile, (red * 255) / 128, (green * 255) / 128, (blue * 255) / 128);
        }
    }
}

void sprite2d_destroy(void *self) {
    sprite2d_instance_t *instance = (sprite2d_instance_t *)self;
    instance->loaded = 0;
}

static const node_property_t sprite2d_properties[] = {
    { "Position X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Position Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Rotation", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_ANGLE, NULL, "Transform", 1 },
    { "Scale X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Scale Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Image Path", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 1, NODE_PROPERTY_KIND_DEFAULT, NULL, "Image", 0 },
    { "Tint", NODE_PROPERTY_TYPE_INT, { .i = 16777215 }, 0, NODE_PROPERTY_KIND_COLOR, NULL, "Image", 0 },
    { "Opacity", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Image", 0 },
    { "Flip X", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_BOOL, NULL, "Image", 0 },
    { "Flip Y", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_BOOL, NULL, "Image", 0 },
    { "Size Width", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Size", 1 },
    { "Size Height", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Size", 1 },
    { "Region Enabled", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_BOOL, NULL, "Region", 2 },
    { "Region X", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Region", 2 },
    { "Region Y", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Region", 2 },
    { "Region Width", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Region", 2 },
    { "Region Height", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Region", 2 },
    { "Frames Horizontal", NODE_PROPERTY_TYPE_INT, { .i = 1 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Frames", 3 },
    { "Frames Vertical", NODE_PROPERTY_TYPE_INT, { .i = 1 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Frames", 3 },
    { "Frames Current", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Frames", 3 },
    { "Offset Centered", NODE_PROPERTY_TYPE_INT, { .i = 1 }, 0, NODE_PROPERTY_KIND_BOOL, NULL, "Offset", 4 },
    { "Offset X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Offset", 4 },
    { "Offset Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Offset", 4 },
    { "Visible", NODE_PROPERTY_TYPE_INT, { .i = 1 }, 0, NODE_PROPERTY_KIND_BOOL, NULL, "Appearance", 5 },
    { "Raw Width", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Raw Image", 6 },
    { "Raw Height", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Raw Image", 6 },
    { "Raw Format", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Raw Image", 6 }
};
static const size_t sprite2d_offsets[] = {
    offsetof(sprite2d_instance_t, position_x),
    offsetof(sprite2d_instance_t, position_y),
    offsetof(sprite2d_instance_t, rotation),
    offsetof(sprite2d_instance_t, scale_x),
    offsetof(sprite2d_instance_t, scale_y),
    offsetof(sprite2d_instance_t, image_path),
    offsetof(sprite2d_instance_t, tint),
    offsetof(sprite2d_instance_t, opacity),
    offsetof(sprite2d_instance_t, flip_x),
    offsetof(sprite2d_instance_t, flip_y),
    offsetof(sprite2d_instance_t, size_width),
    offsetof(sprite2d_instance_t, size_height),
    offsetof(sprite2d_instance_t, region_enabled),
    offsetof(sprite2d_instance_t, region_x),
    offsetof(sprite2d_instance_t, region_y),
    offsetof(sprite2d_instance_t, region_width),
    offsetof(sprite2d_instance_t, region_height),
    offsetof(sprite2d_instance_t, frames_horizontal),
    offsetof(sprite2d_instance_t, frames_vertical),
    offsetof(sprite2d_instance_t, frames_current),
    offsetof(sprite2d_instance_t, offset_centered),
    offsetof(sprite2d_instance_t, offset_x),
    offsetof(sprite2d_instance_t, offset_y),
    offsetof(sprite2d_instance_t, visible),
    offsetof(sprite2d_instance_t, raw_width),
    offsetof(sprite2d_instance_t, raw_height),
    offsetof(sprite2d_instance_t, raw_format)
};
const node_interface_t sprite2d_interface = {
    sprite2d_init, sprite2d_update, sprite2d_draw, sprite2d_destroy,
    sprite2d_properties, sizeof(sprite2d_properties) / sizeof(sprite2d_properties[0]),
    sizeof(sprite2d_instance_t), sprite2d_offsets
};

/* @NODE type=NODE_TYPE_SPRITE_2D name=Sprite2D icon=sprite2d properties=sprite2d_properties */
