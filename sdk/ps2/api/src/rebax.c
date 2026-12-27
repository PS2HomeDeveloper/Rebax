/* Rebax public API for PS2. */
/* @EXPORT_LIBS: -L$(GSKIT)/lib -lgskit -lgskit_toolkit -ldmakit */
/* @EXPORT_INCLUDES: -I$(GSKIT)/include */
#include <stdio.h>
#include <stdlib.h>
#include "rebax.h"
#include <gsKit.h>
#include "engine_context.h"

struct rebax_image_t { int unused; };
static int g_running;

void rebax_log(const char *message) { if (message) printf("[rebax] %s\n", message); }
float rebax_delta_time(void) { return 1.0f / 60.0f; }
int rebax_key_down(int key) { (void)key; return 0; }
int rebax_key_pressed(int key) { (void)key; return 0; }

int rebax_init(void) {
    engine_get_gs_global();
    g_running = 1;
    return 1;
}

int rebax_begin_frame(void) {
    if (!g_running) return 0;
    gsKit_clear(engine_get_gs_global(), GS_SETREG_RGBAQ(0x00, 0x00, 0x00, 0x00, 0x00));
    return 1;
}

void rebax_end_frame(void) {
    GSGLOBAL *global = engine_get_gs_global();
    gsKit_sync_flip(global);
    gsKit_queue_exec(global);
}

void rebax_shutdown(void) {}
void rebax_quit(void) { g_running = 0; }
rebax_image_t *rebax_image_load(const char *path) { (void)path; return NULL; }
void rebax_image_free(rebax_image_t *image) { free(image); }
int rebax_image_draw(rebax_image_t *image, float x, float y, float w, float h) { (void)image; (void)x; (void)y; (void)w; (void)h; return 0; }

static float g_camera2d[3] = { 0.0f, 0.0f, 1.0f };
static float g_camera3d_position[3] = { 9.0f, 7.0f, 9.0f };
static float g_camera3d_rotation[3] = { -0.5030f, 0.7854f, 0.0f };
static float g_camera3d_lens[3] = { 60.0f, 0.1f, 1000.0f };

void rebax_camera2d_set(float x, float y, float zoom) {
    g_camera2d[0] = x;
    g_camera2d[1] = y;
    g_camera2d[2] = zoom > 0.001f ? zoom : 0.001f;
}

void rebax_camera2d_get(float *x, float *y, float *zoom) {
    if (x) *x = g_camera2d[0];
    if (y) *y = g_camera2d[1];
    if (zoom) *zoom = g_camera2d[2];
}

void rebax_camera2d_reset(void) { rebax_camera2d_set(0.0f, 0.0f, 1.0f); }

void rebax_camera3d_set(const float position[3], const float rotation[3], float field_of_view, float near_plane, float far_plane) {
    for (int i = 0; i < 3; i++) {
        g_camera3d_position[i] = position[i];
        g_camera3d_rotation[i] = rotation[i];
    }
    g_camera3d_lens[0] = field_of_view > 1.0f ? (field_of_view < 170.0f ? field_of_view : 170.0f) : 1.0f;
    g_camera3d_lens[1] = near_plane > 0.001f ? near_plane : 0.001f;
    g_camera3d_lens[2] = far_plane > g_camera3d_lens[1] ? far_plane : g_camera3d_lens[1] + 1.0f;
}

void rebax_camera3d_get(float position[3], float rotation[3], float *field_of_view, float *near_plane, float *far_plane) {
    for (int i = 0; i < 3; i++) {
        if (position) position[i] = g_camera3d_position[i];
        if (rotation) rotation[i] = g_camera3d_rotation[i];
    }
    if (field_of_view) *field_of_view = g_camera3d_lens[0];
    if (near_plane) *near_plane = g_camera3d_lens[1];
    if (far_plane) *far_plane = g_camera3d_lens[2];
}

void rebax_camera3d_reset(void) {
    static const float position[3] = { 9.0f, 7.0f, 9.0f };
    static const float rotation[3] = { -0.5030f, 0.7854f, 0.0f };
    rebax_camera3d_set(position, rotation, 60.0f, 0.1f, 1000.0f);
}
