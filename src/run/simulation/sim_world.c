#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "run/simulation/sim_world.h"
#include "render/shape_draw.h"
#include "rebax_sprite2d.h"
#include "scene/transform3d.h"
#include "platform/common/window.h"
#include "formats/image_loader.h"
#include "project/current_project.h"
#include "node_sim_registry_generated.h"

#define SIM_MAX_NODES SCENE_DATA_MAX_NODES
#define SIM_MAX_TEXTURES 64
#define SIM_MAX_WARNINGS 16
#define SIM_WARNING_LENGTH 160
#define SIM_MAX_HOOKS 16
#define SIM_PI 3.14159265358979323846

typedef struct {
    char path[256];
    window_texture_t *texture;
    int width;
    int height;
    int failed;
    size_t bytes;
} sim_texture_t;

typedef struct {
    node_type_t type;
    int parent;
    node_property_value_t *values;
    int property_count;
    sim_transform_t transform;
} sim_node_t;

typedef struct {
    sim_world_frame_hook_t callback;
    void *user_data;
} sim_hook_t;

typedef struct {
    float x;
    float y;
    float zoom;
} sim_camera_2d_t;

typedef struct {
    float position[3];
    float rotation[3];
    float fov;
    float near_plane;
} sim_camera_3d_t;

typedef struct {
    int index;
    float depth;
} sim_depth_item_t;

struct sim_world {
    sim_node_t nodes[SIM_MAX_NODES];
    int node_count;
    int default_camera_3d;
    sim_texture_t textures[SIM_MAX_TEXTURES];
    int texture_count;
    size_t texture_bytes;
    size_t texture_budget;
    int max_texture_size;
    int origin_x;
    int origin_y;
    char warnings[SIM_MAX_WARNINGS][SIM_WARNING_LENGTH];
    int warning_count;
    sim_hook_t hooks[SIM_MAX_HOOKS];
    int hook_count;
    sim_camera_2d_t camera_2d;
    sim_camera_3d_t camera_3d;
};

static char *sim_strdup(const char *value) {
    size_t length;
    char *copy;
    if (value == NULL) value = "";
    length = strlen(value) + 1;
    copy = (char *)malloc(length);
    if (copy != NULL) memcpy(copy, value, length);
    return copy;
}

static void add_warning(sim_world_t *world, const char *message) {
    int i;
    if (world == NULL || message == NULL || message[0] == '\0') return;
    for (i = 0; i < world->warning_count; i++) {
        if (strcmp(world->warnings[i], message) == 0) return;
    }
    if (world->warning_count >= SIM_MAX_WARNINGS) return;
    snprintf(world->warnings[world->warning_count], SIM_WARNING_LENGTH, "%s", message);
    world->warning_count++;
}

static int property_index(const sim_node_t *node, const char *name) {
    const node_registry_entry_t *entry;
    int i;
    if (node == NULL || name == NULL) return -1;
    entry = node_registry_get(node->type);
    if (entry == NULL) return -1;
    for (i = 0; i < node->property_count; i++) {
        if (entry->properties[i].name != NULL &&
            strcmp(entry->properties[i].name, name) == 0) return i;
    }
    return -1;
}

static float property_float(const sim_node_t *node, const char *name,
                            float fallback) {
    int index = property_index(node, name);
    if (index < 0 || node->values == NULL) return fallback;
    return node->values[index].f;
}

static sim_transform_t local_transform(const sim_node_t *node) {
    sim_transform_t transform;
    transform.x = property_float(node, "Position X", 0.0f);
    transform.y = property_float(node, "Position Y", 0.0f);
    transform.rotation = property_float(node, "Rotation", 0.0f);
    transform.scale_x = property_float(node, "Scale X", 1.0f);
    transform.scale_y = property_float(node, "Scale Y", 1.0f);
    return transform;
}

static sim_transform_t combine_transform(sim_transform_t parent,
                                         sim_transform_t local) {
    sim_transform_t result;
    float cosine = cosf(parent.rotation);
    float sine = sinf(parent.rotation);
    result.x = parent.x + cosine * local.x * parent.scale_x -
               sine * local.y * parent.scale_y;
    result.y = parent.y + sine * local.x * parent.scale_x +
               cosine * local.y * parent.scale_y;
    result.rotation = parent.rotation + local.rotation;
    result.scale_x = parent.scale_x * local.scale_x;
    result.scale_y = parent.scale_y * local.scale_y;
    return result;
}

static void release_contents(sim_world_t *world) {
    int i;
    int property;
    const node_registry_entry_t *entry;
    if (world == NULL) return;
    for (i = 0; i < world->texture_count; i++) {
        window_destroy_texture(world->textures[i].texture);
    }
    for (i = 0; i < world->node_count; i++) {
        entry = node_registry_get(world->nodes[i].type);
        if (world->nodes[i].values != NULL) {
            for (property = 0; property < world->nodes[i].property_count; property++) {
                if (entry != NULL &&
                    entry->properties[property].type == NODE_PROPERTY_TYPE_STRING) {
                    free(world->nodes[i].values[property].s);
                }
            }
            free(world->nodes[i].values);
        }
    }
    world->node_count = 0;
    world->texture_count = 0;
    world->texture_bytes = 0;
}

static sim_texture_t *texture_for(sim_world_t *world, const char *path,
                                  int raw_width, int raw_height, int raw_format) {
    sim_texture_t *texture;
    unsigned char *pixels;
    int width;
    int height;
    int i;
    if (path == NULL || path[0] == '\0') return NULL;
    for (i = 0; i < world->texture_count; i++) {
        if (strcmp(world->textures[i].path, path) == 0) return &world->textures[i];
    }
    if (world->texture_count >= SIM_MAX_TEXTURES) {
        add_warning(world, "Simulation texture limit reached");
        return NULL;
    }
    texture = &world->textures[world->texture_count++];
    memset(texture, 0, sizeof(*texture));
    snprintf(texture->path, sizeof(texture->path), "%s", path);
    width = 0;
    height = 0;
    pixels = image_loader_editor_load(path, &width, &height,
                                      raw_width, raw_height, raw_format);
    if (pixels == NULL || width <= 0 || height <= 0) {
        free(pixels);
        texture->failed = 1;
        add_warning(world, "Simulation image could not be loaded");
        return texture;
    }
    if (world->max_texture_size > 0 &&
        (width > world->max_texture_size || height > world->max_texture_size)) {
        free(pixels);
        texture->failed = 1;
        add_warning(world, "Simulation texture exceeds profile size");
        return texture;
    }
    texture->texture = window_create_texture(pixels, width, height);
    window_texture_set_nearest(texture->texture);
    free(pixels);
    texture->width = width;
    texture->height = height;
    texture->bytes = (size_t)width * (size_t)height * 4u;
    if (texture->texture == NULL) {
        texture->failed = 1;
        add_warning(world, "Simulation texture could not be created");
        return texture;
    }
    world->texture_bytes += texture->bytes;
    if (world->texture_budget > 0 && world->texture_bytes > world->texture_budget) {
        add_warning(world, "Simulation texture memory budget exceeded");
    }
    return texture;
}

sim_world_t *sim_world_create(void) {
    return (sim_world_t *)calloc(1, sizeof(sim_world_t));
}

void sim_world_destroy(sim_world_t *world) {
    if (world == NULL) return;
    release_contents(world);
    free(world);
}

void sim_world_set_limits(sim_world_t *world, int texture_memory_mb,
                          int max_texture_size) {
    if (world == NULL) return;
    world->texture_budget = texture_memory_mb > 0 ?
        (size_t)texture_memory_mb * 1024u * 1024u : 0;
    world->max_texture_size = max_texture_size > 0 ? max_texture_size : 0;
}

void sim_world_set_origin(sim_world_t *world, int x, int y) {
    if (world == NULL) return;
    world->origin_x = x;
    world->origin_y = y;
}

static void check_unused_images(sim_world_t *world) {
    int i, p;
    for (i = 0; i < world->node_count; i++) {
        const sim_node_t *node = &world->nodes[i];
        const node_registry_entry_t *entry = node_registry_get(node->type);
        if (node->values == NULL || entry == NULL) continue;
        for (p = 0; p < node->property_count && p < entry->property_count; p++) {
            if (entry->properties[p].is_asset_path != 3 || node->values[p].s == NULL || node->values[p].s[0] == '\0') continue;
            add_warning(world, "An image is set that the game does not use yet: it is left out of the build");
            return;
        }
    }
}

static void check_shape_textures(sim_world_t *world) {
    const project_settings_t *settings = current_project_get_settings();
    int i;
    if (settings == NULL || settings->type != PROJECT_TYPE_PS2) return;
    for (i = 0; i < world->node_count; i++) {
        sim_node_t *node = &world->nodes[i];
        int image_index, width = 0, height = 0;
        unsigned char *pixels;
        if (node->values == NULL || property_index(node, "Shape") < 0) continue;
        image_index = property_index(node, "Base Color Image");
        if (image_index < 0 || node->values[image_index].s == NULL || node->values[image_index].s[0] == '\0') continue;
        pixels = image_loader_editor_load(node->values[image_index].s, &width, &height, 0, 0, 0);
        free(pixels);
        if (width > 0 && height > 0 && ((width & (width - 1)) != 0 || (height & (height - 1)) != 0))
            add_warning(world, "Texture size is not a power of two: tiling is ignored on this console");
    }
}

int sim_world_build_from_scene(sim_world_t *world) {
    int scene_count;
    int i;
    if (world == NULL) return 0;
    release_contents(world);
    scene_count = scene_data_get_node_count();
    if (scene_count < 0) scene_count = 0;
    if (scene_count > SIM_MAX_NODES) {
        scene_count = SIM_MAX_NODES;
        add_warning(world, "Simulation node limit reached");
    }
    for (i = 0; i < scene_count; i++) {
        const node_registry_entry_t *entry;
        node_property_value_t *source;
        sim_node_t *node;
        int property;
        entry = node_registry_get(scene_data_get_type(i));
        if (entry == NULL || entry->property_count < 0) {
            add_warning(world, "Simulation scene contains an unknown node");
            continue;
        }
        node = &world->nodes[world->node_count];
        memset(node, 0, sizeof(*node));
        node->type = scene_data_get_type(i);
        node->parent = scene_data_get_parent(i);
        if (node->parent < -1 || node->parent >= i) node->parent = -1;
        node->property_count = entry->property_count;
        source = scene_data_get_values(i);
        if (node->property_count > 0) {
            node->values = (node_property_value_t *)calloc(
                (size_t)node->property_count, sizeof(*node->values));
            if (node->values == NULL) {
                release_contents(world);
                return 0;
            }
            for (property = 0; property < node->property_count; property++) {
                if (source != NULL && entry->properties[property].type ==
                    NODE_PROPERTY_TYPE_STRING) {
                    node->values[property].s = sim_strdup(source[property].s);
                } else if (source != NULL) {
                    node->values[property] = source[property];
                }
            }
        }
        node->transform = local_transform(node);
        if (node->parent >= 0) {
            node->transform = combine_transform(
                world->nodes[node->parent].transform, node->transform);
        }
        world->node_count++;
    }
    check_shape_textures(world);
    check_unused_images(world);
    return 1;
}

static const node_sim_registry_entry_t *simulation_entry(node_type_t type) {
    int i;
    for (i = 0; i < NODE_SIM_REGISTRY_GENERATED_COUNT; i++) {
        if ((node_type_t)g_node_sim_registry[i].type == type) {
            return &g_node_sim_registry[i];
        }
    }
    return NULL;
}

void sim_world_update(sim_world_t *world, float delta_time) {
    int i;
    const node_sim_registry_entry_t *entry;
    if (world == NULL) return;
    for (i = 0; i < world->node_count; i++) {
        entry = simulation_entry(world->nodes[i].type);
        if (entry != NULL && entry->update != NULL) {
            entry->update(world, i, delta_time);
        }
    }
    for (i = 0; i < world->hook_count; i++) {
        if (world->hooks[i].callback != NULL) {
            world->hooks[i].callback(world, delta_time, world->hooks[i].user_data);
        }
    }
}

static int property_int(const sim_node_t *node, const char *name, int fallback) {
    int index = property_index(node, name);
    if (index < 0 || node->values == NULL) return fallback;
    return node->values[index].i;
}

static int compare_depth(const void *a, const void *b) {
    float da = ((const sim_depth_item_t *)a)->depth, db = ((const sim_depth_item_t *)b)->depth;
    return da < db ? -1 : (da > db ? 1 : 0);
}

static void node_world_transform_3d(const sim_world_t *world, int index, float out[9]) {
    static const float identity[9] = { 0, 0, 0, 0, 0, 0, 1, 1, 1 };
    const sim_node_t *node = &world->nodes[index];
    int parent = node->parent, guard = 0, i;
    for (i = 0; i < 9; i++) out[i] = identity[i];
    if (node->values == NULL || property_index(node, "Position Z") < 0) return;
    for (i = 0; i < 9; i++) out[i] = node->values[i].f;
    while (parent >= 0 && parent < world->node_count && guard++ < SIM_MAX_NODES) {
        const sim_node_t *up = &world->nodes[parent];
        if (up->values != NULL && property_index(up, "Position Z") >= 0) {
            float parent_transform[9];
            for (i = 0; i < 9; i++) parent_transform[i] = up->values[i].f;
            transform3d_to_world(parent_transform, out);
        }
        parent = up->parent;
    }
}

static void find_cameras(sim_world_t *world) {
    int i, have_2d = 0, have_3d = 0;
    world->camera_2d.x = 0.0f;
    world->camera_2d.y = 0.0f;
    world->camera_2d.zoom = 1.0f;
    world->camera_3d.position[0] = 9.0f;
    world->camera_3d.position[1] = 7.0f;
    world->camera_3d.position[2] = 9.0f;
    world->camera_3d.rotation[0] = -0.5030f;
    world->camera_3d.rotation[1] = 0.7854f;
    world->camera_3d.rotation[2] = 0.0f;
    world->camera_3d.fov = 60.0f;
    world->camera_3d.near_plane = 0.1f;
    world->default_camera_3d = 0;
    for (i = 0; i < world->node_count; i++) {
        const sim_node_t *node = &world->nodes[i];
        if (node->type == NODE_TYPE_CAMERA_2D && !have_2d && property_int(node, "Current", 0)) {
            float zoom = property_float(node, "Zoom", 1.0f);
            world->camera_2d.x = node->transform.x;
            world->camera_2d.y = node->transform.y;
            world->camera_2d.zoom = zoom > 0.01f ? zoom : 1.0f;
            have_2d = 1;
        } else if (node->type == NODE_TYPE_CAMERA_3D && !have_3d && property_int(node, "Current", 0)) {
            float transform[9];
            int k;
            node_world_transform_3d(world, i, transform);
            for (k = 0; k < 3; k++) {
                world->camera_3d.position[k] = transform[k];
                world->camera_3d.rotation[k] = transform[3 + k];
            }
            world->camera_3d.fov = property_float(node, "Field Of View", 60.0f);
            world->camera_3d.near_plane = property_float(node, "Near Plane", 0.1f);
            have_3d = 1;
        }
    }
    for (i = 0; i < world->node_count && !have_3d; i++) {
        if (world->nodes[i].type == NODE_TYPE_SHAPE_3D) world->default_camera_3d = 1;
    }
}

void sim_world_draw(sim_world_t *world) {
    int i, shapes = 0;
    sim_depth_item_t items[SIM_MAX_NODES];
    shape_draw_camera_t camera;
    const node_sim_registry_entry_t *entry;
    if (world == NULL) return;
    find_cameras(world);
    shape_draw_camera_from_rotation(&camera, world->camera_3d.position, world->camera_3d.rotation, world->camera_3d.fov,
                                    world->camera_3d.near_plane, (float)world->origin_x, (float)world->origin_y,
                                    (float)world->origin_y * 2.0f);
    for (i = 0; i < world->node_count; i++) {
        if (world->nodes[i].type == NODE_TYPE_SHAPE_3D) {
            float transform[9], sx, sy, depth;
            node_world_transform_3d(world, i, transform);
            shape_draw_world_to_screen(&camera, transform, &sx, &sy, &depth);
            items[shapes].index = i;
            items[shapes].depth = -depth;
            shapes++;
        }
    }
    qsort(items, (size_t)shapes, sizeof(items[0]), compare_depth);
    for (i = 0; i < shapes; i++) {
        entry = simulation_entry(NODE_TYPE_SHAPE_3D);
        if (entry != NULL && entry->draw != NULL) entry->draw(world, items[i].index);
    }
    for (i = 0; i < world->node_count; i++) {
        if (world->nodes[i].type == NODE_TYPE_SHAPE_3D) continue;
        entry = simulation_entry(world->nodes[i].type);
        if (entry != NULL && entry->draw != NULL) entry->draw(world, i);
    }
}

void sim_world_draw_shape3d(sim_world_t *world, int node_index) {
    sim_node_t *node;
    shape_draw_camera_t camera;
    float transform[9];
    if (world == NULL || node_index < 0 || node_index >= world->node_count) return;
    node = &world->nodes[node_index];
    if (node->values == NULL || !property_int(node, "Visible", 1)) return;
    node_world_transform_3d(world, node_index, transform);
    shape_draw_camera_from_rotation(&camera, world->camera_3d.position, world->camera_3d.rotation, world->camera_3d.fov,
                                    world->camera_3d.near_plane, (float)world->origin_x, (float)world->origin_y,
                                    (float)world->origin_y * 2.0f);
    {
        shape_draw_params_t params;
        int model_index = property_index(node, "Model"), image_index = property_index(node, "Base Color Image");
        params.shape = property_int(node, "Shape", 0);
        params.detail = property_int(node, "Detail", 16);
        params.model_path = model_index >= 0 ? node->values[model_index].s : NULL;
        params.transform = transform;
        params.color = property_int(node, "Color", 0xFFFFFF);
        params.wireframe = property_int(node, "Wireframe", 0);
        params.selected = 0;
        params.texture_path = image_index >= 0 ? node->values[image_index].s : NULL;
        params.tile_x = property_float(node, "Base Color Tile X", 1.0f);
        params.tile_y = property_float(node, "Base Color Tile Y", 1.0f);
        params.offset_x = property_float(node, "Base Color Offset X", 0.0f);
        params.offset_y = property_float(node, "Base Color Offset Y", 0.0f);
        shape_draw_mesh(&camera, &params);
    }
}

void sim_world_draw_sprite(sim_world_t *world, int node_index) {
    sim_node_t *node;
    sim_texture_t *texture;
    int path_index;
    int raw_width, raw_height, raw_format;
    int source[4], tint, opacity;
    float zoom, scale_x, scale_y, base_w, base_h, draw_w, draw_h, left, top, pivot_x, pivot_y, angle, cs, sn, local_x, local_y;
    int flip_x, flip_y;
    if (world == NULL || node_index < 0 || node_index >= world->node_count) return;
    node = &world->nodes[node_index];
    path_index = property_index(node, "Image Path");
    if (path_index < 0 || node->values == NULL) return;
    if (!property_int(node, "Visible", 1)) return;
    raw_width = property_int(node, "Raw Width", 0);
    raw_height = property_int(node, "Raw Height", 0);
    raw_format = property_int(node, "Raw Format", 0);
    texture = texture_for(world, node->values[path_index].s, raw_width, raw_height, raw_format);
    if (texture == NULL || texture->failed || texture->texture == NULL) return;
    zoom = world->camera_2d.zoom;
    sprite2d_source_rect(texture->width, texture->height, property_int(node, "Region Enabled", 0), property_int(node, "Region X", 0),
                         property_int(node, "Region Y", 0), property_int(node, "Region Width", 0), property_int(node, "Region Height", 0),
                         property_int(node, "Frames Horizontal", 1), property_int(node, "Frames Vertical", 1),
                         property_int(node, "Frames Current", 0), source);
    scale_x = property_float(node, "Scale X", 1.0f) * zoom;
    scale_y = property_float(node, "Scale Y", 1.0f) * zoom;
    flip_x = property_int(node, "Flip X", 0) != (scale_x < 0.0f);
    flip_y = property_int(node, "Flip Y", 0) != (scale_y < 0.0f);
    if (scale_x < 0.0f) scale_x = -scale_x;
    if (scale_y < 0.0f) scale_y = -scale_y;
    base_w = property_float(node, "Size Width", 0.0f);
    base_h = property_float(node, "Size Height", 0.0f);
    draw_w = (base_w > 0.0f ? base_w : (float)source[2]) * scale_x;
    draw_h = (base_h > 0.0f ? base_h : (float)source[3]) * scale_y;
    if (draw_w < 1.0f || draw_h < 1.0f) return;
    left = (property_int(node, "Offset Centered", 1) ? -draw_w * 0.5f : 0.0f) + property_float(node, "Offset X", 0.0f) * scale_x;
    top = (property_int(node, "Offset Centered", 1) ? -draw_h * 0.5f : 0.0f) + property_float(node, "Offset Y", 0.0f) * scale_y;
    pivot_x = (node->transform.x - world->camera_2d.x) * zoom + (float)world->origin_x;
    pivot_y = (node->transform.y - world->camera_2d.y) * zoom + (float)world->origin_y;
    angle = node->transform.rotation;
    cs = cosf(angle);
    sn = sinf(angle);
    local_x = left + draw_w * 0.5f;
    local_y = top + draw_h * 0.5f;
    tint = property_int(node, "Tint", 0xFFFFFF);
    opacity = (int)(property_float(node, "Opacity", 1.0f) * 255.0f);
    if (opacity < 0) opacity = 0;
    if (opacity > 255) opacity = 255;
    window_texture_set_modulate(texture->texture, (unsigned char)((tint >> 16) & 255), (unsigned char)((tint >> 8) & 255), (unsigned char)(tint & 255));
    window_texture_set_alpha(texture->texture, (unsigned char)opacity);
    window_draw_texture_region_flipped(texture->texture, source[0], source[1], source[2], source[3],
                                       (int)(pivot_x + local_x * cs - local_y * sn - draw_w * 0.5f),
                                       (int)(pivot_y + local_x * sn + local_y * cs - draw_h * 0.5f),
                                       (int)draw_w, (int)draw_h,
                                       (double)angle * 180.0 / SIM_PI, flip_x, flip_y);
    window_texture_set_modulate(texture->texture, 255, 255, 255);
    window_texture_set_alpha(texture->texture, 255);
}

int sim_world_register_frame_hook(sim_world_t *world,
                                  sim_world_frame_hook_t callback,
                                  void *user_data) {
    if (world == NULL || callback == NULL || world->hook_count >= SIM_MAX_HOOKS) return 0;
    world->hooks[world->hook_count].callback = callback;
    world->hooks[world->hook_count].user_data = user_data;
    world->hook_count++;
    return 1;
}

void sim_world_unregister_frame_hook(sim_world_t *world,
                                     sim_world_frame_hook_t callback,
                                     void *user_data) {
    int i;
    if (world == NULL) return;
    for (i = 0; i < world->hook_count; i++) {
        if (world->hooks[i].callback == callback &&
            world->hooks[i].user_data == user_data) {
            world->hooks[i] = world->hooks[world->hook_count - 1];
            world->hook_count--;
            return;
        }
    }
}

int sim_world_uses_default_camera(const sim_world_t *world) {
    return world != NULL && world->default_camera_3d;
}

int sim_world_get_node_count(const sim_world_t *world) {
    return world != NULL ? world->node_count : 0;
}

int sim_world_get_transform(const sim_world_t *world, int index,
                            sim_transform_t *out) {
    if (world == NULL || out == NULL || index < 0 || index >= world->node_count) return 0;
    *out = world->nodes[index].transform;
    return 1;
}

int sim_world_get_property(const sim_world_t *world, int index,
                           const char *name, node_property_value_t *out) {
    int property;
    if (world == NULL || out == NULL || index < 0 || index >= world->node_count) return 0;
    property = property_index(&world->nodes[index], name);
    if (property < 0 || world->nodes[index].values == NULL) return 0;
    *out = world->nodes[index].values[property];
    return 1;
}

int sim_world_set_property(sim_world_t *world, int index, const char *name,
                           node_property_value_t value) {
    const node_registry_entry_t *entry;
    int property;
    if (world == NULL || index < 0 || index >= world->node_count) return 0;
    property = property_index(&world->nodes[index], name);
    entry = node_registry_get(world->nodes[index].type);
    if (property < 0 || entry == NULL || world->nodes[index].values == NULL) return 0;
    if (entry->properties[property].type == NODE_PROPERTY_TYPE_STRING) {
        free(world->nodes[index].values[property].s);
        world->nodes[index].values[property].s = sim_strdup(value.s);
    } else {
        world->nodes[index].values[property] = value;
    }
    return 1;
}

const char *sim_world_warning(const sim_world_t *world) {
    return sim_world_warning_at(world, 0);
}

int sim_world_warning_count(const sim_world_t *world) {
    return world != NULL ? world->warning_count : 0;
}

const char *sim_world_warning_at(const sim_world_t *world, int index) {
    if (world == NULL || index < 0 || index >= world->warning_count) return "";
    return world->warnings[index];
}
