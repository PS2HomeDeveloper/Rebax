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
#include "camera3d.h"
#include "rebax.h"

static void camera3d_apply(const camera3d_instance_t *camera) {
    float position[3] = { camera->position_x, camera->position_y, camera->position_z };
    float rotation[3] = { camera->rotation_x, camera->rotation_y, camera->rotation_z };
    rebax_camera3d_set(position, rotation, camera->field_of_view, camera->near_plane, camera->far_plane);
}

void camera3d_init(void *self) {
    camera3d_instance_t *camera = (camera3d_instance_t *)self;
    if (camera->current) camera3d_apply(camera);
}

void camera3d_update(void *self, float delta_time) {
    camera3d_instance_t *camera = (camera3d_instance_t *)self;
    (void)delta_time;
    if (camera->current) camera3d_apply(camera);
}

void camera3d_draw(void *self) { (void)self; }

void camera3d_destroy(void *self) {
    camera3d_instance_t *camera = (camera3d_instance_t *)self;
    if (camera->current) rebax_camera3d_reset();
}

static const node_property_t camera3d_properties[] = {
    { "Position X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Position Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Position Z", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Rotation X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_ANGLE, NULL, "Transform", 1 },
    { "Rotation Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_ANGLE, NULL, "Transform", 1 },
    { "Rotation Z", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_ANGLE, NULL, "Transform", 1 },
    { "Scale X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_HIDDEN, NULL, "Transform", 1 },
    { "Scale Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_HIDDEN, NULL, "Transform", 1 },
    { "Scale Z", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_HIDDEN, NULL, "Transform", 1 },
    { "Field Of View", NODE_PROPERTY_TYPE_FLOAT, { .f = 60.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Camera", 0 },
    { "Near Plane", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.1f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Camera", 0 },
    { "Far Plane", NODE_PROPERTY_TYPE_FLOAT, { .f = 1000.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Camera", 0 },
    { "Current", NODE_PROPERTY_TYPE_INT, { .i = 1 }, 0, NODE_PROPERTY_KIND_BOOL, NULL, "Camera", 0 }
};
static const size_t camera3d_offsets[] = {
    offsetof(camera3d_instance_t, position_x),
    offsetof(camera3d_instance_t, position_y),
    offsetof(camera3d_instance_t, position_z),
    offsetof(camera3d_instance_t, rotation_x),
    offsetof(camera3d_instance_t, rotation_y),
    offsetof(camera3d_instance_t, rotation_z),
    offsetof(camera3d_instance_t, scale_x),
    offsetof(camera3d_instance_t, scale_y),
    offsetof(camera3d_instance_t, scale_z),
    offsetof(camera3d_instance_t, field_of_view),
    offsetof(camera3d_instance_t, near_plane),
    offsetof(camera3d_instance_t, far_plane),
    offsetof(camera3d_instance_t, current)
};
const node_interface_t camera3d_interface = {
    camera3d_init, camera3d_update, camera3d_draw, camera3d_destroy,
    camera3d_properties, (int)(sizeof(camera3d_properties) / sizeof(camera3d_properties[0])),
    sizeof(camera3d_instance_t), camera3d_offsets
};

/* @NODE type=NODE_TYPE_CAMERA_3D name=Camera3D icon=camera3d properties=camera3d_properties */
