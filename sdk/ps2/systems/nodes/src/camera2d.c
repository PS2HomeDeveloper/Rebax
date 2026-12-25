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


#include <stddef.h>
#include "node_interface.h"
#include "camera2d.h"
#include "rebax.h"

void camera2d_init(void *self) {
    camera2d_instance_t *camera = (camera2d_instance_t *)self;
    if (camera->current) rebax_camera2d_set(camera->position_x, camera->position_y, camera->zoom);
}

void camera2d_update(void *self, float delta_time) {
    camera2d_instance_t *camera = (camera2d_instance_t *)self;
    (void)delta_time;
    if (camera->current) rebax_camera2d_set(camera->position_x, camera->position_y, camera->zoom);
}

void camera2d_draw(void *self) { (void)self; }

void camera2d_destroy(void *self) {
    camera2d_instance_t *camera = (camera2d_instance_t *)self;
    if (camera->current) rebax_camera2d_reset();
}

static const node_property_t camera2d_properties[] = {
    { "Position X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Position Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Rotation", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_HIDDEN, NULL, "Transform", 1 },
    { "Scale X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_HIDDEN, NULL, "Transform", 1 },
    { "Scale Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_HIDDEN, NULL, "Transform", 1 },
    { "Zoom", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Camera", 0 },
    { "Current", NODE_PROPERTY_TYPE_INT, { .i = 1 }, 0, NODE_PROPERTY_KIND_BOOL, NULL, "Camera", 0 }
};
static const size_t camera2d_offsets[] = {
    offsetof(camera2d_instance_t, position_x),
    offsetof(camera2d_instance_t, position_y),
    offsetof(camera2d_instance_t, rotation),
    offsetof(camera2d_instance_t, scale_x),
    offsetof(camera2d_instance_t, scale_y),
    offsetof(camera2d_instance_t, zoom),
    offsetof(camera2d_instance_t, current)
};
const node_interface_t camera2d_interface = {
    camera2d_init, camera2d_update, camera2d_draw, camera2d_destroy,
    camera2d_properties, (int)(sizeof(camera2d_properties) / sizeof(camera2d_properties[0])),
    sizeof(camera2d_instance_t), camera2d_offsets
};

/* @NODE type=NODE_TYPE_CAMERA_2D name=Camera2D icon=camera2d properties=camera2d_properties */
