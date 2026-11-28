/* Rebax Engine public native API implementation. */
/* @EXPORT_LIBS: -lSDL2 -lm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <SDL2/SDL.h>
#include "rebax.h"
#include "engine_context.h"
#include "engine_input.h"
#include "asset_image.h"
#include "scene_runtime.h"
#include "node_interface.h"
#include "rebax_project_config.h"

struct rebax_image_t { unsigned char *pixels; int width, height; SDL_Texture *texture; };
static int g_quit_requested;

void rebax_log(const char *message) { if (message) fprintf(stderr, "[rebax] %s\n", message); }
float rebax_delta_time(void) { return engine_context_delta_time(); }
int rebax_key_down(int key) { return key >= 0 && key < SDL_NUM_SCANCODES && engine_input_key_down((SDL_Scancode)key); }
int rebax_key_pressed(int key) { return key >= 0 && key < SDL_NUM_SCANCODES && engine_input_key_pressed((SDL_Scancode)key); }
#define REBAX_MAX_NODES 4096
static struct { const char *name; const node_interface_t *iface; void *instance; int visible; int parent; } g_nodes[REBAX_MAX_NODES];
static int g_node_count;

int rebax_runtime_register(const char *name, const node_interface_t *iface, void *instance, int parent) {
    if (g_node_count >= REBAX_MAX_NODES) return -1;
    g_nodes[g_node_count].name = name;
    g_nodes[g_node_count].iface = iface;
    g_nodes[g_node_count].instance = instance;
    g_nodes[g_node_count].visible = 1;
    g_nodes[g_node_count].parent = parent;
    return g_node_count++;
}
int rebax_runtime_visible(int node) {
    int guard = 0;
    if (node < 0 || node >= g_node_count) return 1;
    for (int n = node; n >= 0 && guard++ < REBAX_MAX_NODES; n = g_nodes[n].parent) if (!g_nodes[n].visible) return 0;
    return 1;
}

static void *typed_property(int node, const char *name, int type) {
    if (node < 0 || node >= g_node_count || !name) return NULL;
    const node_interface_t *iface = g_nodes[node].iface;
    for (int i = 0; i < iface->property_count; i++) {
        if (iface->properties[i].type == type && strcmp(iface->properties[i].name, name) == 0)
            return ((char *)g_nodes[node].instance + iface->property_offsets[i]);
    }
    return NULL;
}
static float *float_property(int node, const char *name) { return (float *)typed_property(node, name, NODE_PROPERTY_TYPE_FLOAT); }
static int *int_property(int node, const char *name) { return (int *)typed_property(node, name, NODE_PROPERTY_TYPE_INT); }
static float origin_offset(const char *name) {
    if (strcmp(name, "Position X") == 0) return (float)REBAX_PROJECT_WIDTH * 0.5f;
    if (strcmp(name, "Position Y") == 0) return (float)REBAX_PROJECT_HEIGHT * 0.5f;
    return 0.0f;
}

typedef struct { float x, y, r, sx, sy; } world_t;
static int read_world(int node, world_t *w) {
    float *x = float_property(node, "Position X"), *y = float_property(node, "Position Y");
    float *r = float_property(node, "Rotation"), *sx = float_property(node, "Scale X"), *sy = float_property(node, "Scale Y");
    if (!x || !y) return 0;
    w->x = *x; w->y = *y; w->r = r ? *r : 0.0f; w->sx = sx ? *sx : 1.0f; w->sy = sy ? *sy : 1.0f;
    return 1;
}
static void write_world(int node, const world_t *w) {
    float *x = float_property(node, "Position X"), *y = float_property(node, "Position Y");
    float *r = float_property(node, "Rotation"), *sx = float_property(node, "Scale X"), *sy = float_property(node, "Scale Y");
    if (x) *x = w->x;
    if (y) *y = w->y;
    if (r) *r = w->r;
    if (sx) *sx = w->sx;
    if (sy) *sy = w->sy;
}
static int is_descendant(int node, int ancestor) {
    int guard = 0;
    for (int p = g_nodes[node].parent; p >= 0 && guard++ < REBAX_MAX_NODES; p = g_nodes[p].parent) if (p == ancestor) return 1;
    return 0;
}
static void apply_world(int node, const world_t *next) {
    world_t before;
    if (!read_world(node, &before)) return;
    float c0 = cosf(-before.r), s0 = sinf(-before.r), c1 = cosf(next->r), s1 = sinf(next->r);
    float ratio_x = fabsf(before.sx) > 0.0001f ? next->sx / before.sx : 1.0f;
    float ratio_y = fabsf(before.sy) > 0.0001f ? next->sy / before.sy : 1.0f;
    for (int i = 0; i < g_node_count; i++) {
        world_t child;
        if (i == node || !is_descendant(i, node) || !read_world(i, &child)) continue;
        float dx = child.x - before.x, dy = child.y - before.y;
        float lx = dx * c0 - dy * s0, ly = dx * s0 + dy * c0;
        if (fabsf(before.sx) > 0.0001f) lx /= before.sx;
        if (fabsf(before.sy) > 0.0001f) ly /= before.sy;
        lx *= next->sx; ly *= next->sy;
        child.x = next->x + lx * c1 - ly * s1;
        child.y = next->y + lx * s1 + ly * c1;
        child.r += next->r - before.r;
        child.sx *= ratio_x;
        child.sy *= ratio_y;
        write_world(i, &child);
    }
    write_world(node, next);
}

int rebax_node_get_float(int node, const char *property, float *out_value) { float *p = float_property(node, property); if (!p || !out_value) return 0; *out_value = *p - origin_offset(property); return 1; }
int rebax_node_set_float(int node, const char *property, float value) {
    world_t w;
    if (!float_property(node, property)) return 0;
    if (read_world(node, &w)) {
        value += origin_offset(property);
        if (strcmp(property, "Position X") == 0) w.x = value;
        else if (strcmp(property, "Position Y") == 0) w.y = value;
        else if (strcmp(property, "Rotation") == 0) w.r = value;
        else if (strcmp(property, "Scale X") == 0) w.sx = value;
        else if (strcmp(property, "Scale Y") == 0) w.sy = value;
        else { *float_property(node, property) = value - origin_offset(property); return 1; }
        apply_world(node, &w);
        return 1;
    }
    *float_property(node, property) = value;
    return 1;
}
int rebax_node_get_int(int node, const char *property, int *out_value) { int *p = int_property(node, property); if (!p || !out_value) return 0; *out_value = *p; return 1; }
int rebax_node_set_int(int node, const char *property, int value) { int *p = int_property(node, property); if (!p) return 0; *p = value; return 1; }
int rebax_find_node(const char *path) {
    if (!path) return -1;
    for (int i = 0; i < g_node_count; i++) {
        if (g_nodes[i].name && strcmp(g_nodes[i].name, path) == 0) return i;
    }
    return -1;
}
int rebax_node(const char *path) { return rebax_find_node(path); }
int rebax_node_get_transform2d(int node, rebax_transform2d_t *out_transform) {
    world_t w;
    if (!out_transform || !read_world(node, &w)) return 0;
    out_transform->position.x = w.x - (float)REBAX_PROJECT_WIDTH * 0.5f;
    out_transform->position.y = w.y - (float)REBAX_PROJECT_HEIGHT * 0.5f;
    out_transform->rotation = w.r;
    out_transform->scale.x = w.sx;
    out_transform->scale.y = w.sy;
    return 1;
}
int rebax_node_set_transform2d(int node, const rebax_transform2d_t *transform) {
    world_t w;
    if (!transform || !read_world(node, &w)) return 0;
    w.x = transform->position.x + (float)REBAX_PROJECT_WIDTH * 0.5f;
    w.y = transform->position.y + (float)REBAX_PROJECT_HEIGHT * 0.5f;
    w.r = transform->rotation;
    w.sx = transform->scale.x;
    w.sy = transform->scale.y;
    apply_world(node, &w);
    return 1;
}
int rebax_node_set_position(int node, float x, float y) {
    world_t w;
    if (!read_world(node, &w)) return 0;
    w.x = x + (float)REBAX_PROJECT_WIDTH * 0.5f;
    w.y = y + (float)REBAX_PROJECT_HEIGHT * 0.5f;
    apply_world(node, &w);
    return 1;
}
int rebax_node_move(int node, float dx, float dy) {
    world_t w;
    if (!read_world(node, &w)) return 0;
    w.x += dx;
    w.y += dy;
    apply_world(node, &w);
    return 1;
}
int rebax_node_set_rotation(int node, float radians) {
    world_t w;
    if (!read_world(node, &w)) return 0;
    w.r = radians;
    apply_world(node, &w);
    return 1;
}
int rebax_node_set_scale(int node, float x, float y) {
    world_t w;
    if (!read_world(node, &w)) return 0;
    w.sx = x;
    w.sy = y;
    apply_world(node, &w);
    return 1;
}
int rebax_node_set_visible(int node, int visible) {
    if (node < 0 || node >= g_node_count) return 0;
    g_nodes[node].visible = visible != 0;
    return 1;
}
int rebax_node_is_visible(int node) { return rebax_runtime_visible(node); }
rebax_image_t *rebax_image_load(const char *asset_path) {
    rebax_image_t *image;
    if (!asset_path) return NULL;
    image = (rebax_image_t *)calloc(1, sizeof(*image));
    if (!image) return NULL;
    image->pixels = asset_image_load(asset_path, &image->width, &image->height);
    if (!image->pixels) { free(image); return NULL; }
    SDL_Renderer *renderer = engine_context_get_renderer();
    if (renderer) image->texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, image->width, image->height);
    if (image->texture) SDL_UpdateTexture(image->texture, NULL, image->pixels, image->width * 4);
    return image;
}
void rebax_image_free(rebax_image_t *image) { if (!image) return; if (image->texture) SDL_DestroyTexture(image->texture); asset_image_free(image->pixels); free(image); }
int rebax_image_draw(rebax_image_t *image, float x, float y, float width, float height) {
    if (!image || !image->texture) return 0;
    SDL_Rect dst = {(int)x, (int)y, width > 0 ? (int)width : image->width, height > 0 ? (int)height : image->height};
    return SDL_RenderCopy(engine_context_get_renderer(), image->texture, NULL, &dst) == 0;
}
void rebax_quit(void) { g_quit_requested = 1; SDL_Event event; memset(&event, 0, sizeof(event)); event.type = SDL_QUIT; SDL_PushEvent(&event); }
