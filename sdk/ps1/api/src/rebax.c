/* Rebax public API for PS1. */
#include <stdio.h>
#include <stdlib.h>
#include "rebax.h"
#include "engine_context.h"

struct rebax_image_t { int unused; };
static int g_running;

void rebax_log(const char *message) { if (message) printf("[rebax] %s\n", message); }
float rebax_delta_time(void) { return 1.0f / 60.0f; }
int rebax_key_down(int key) { (void)key; return 0; }
int rebax_key_pressed(int key) { (void)key; return 0; }

int rebax_init(void) {
    ps1_engine_init(ps1_engine_context(), 320, 240, 0);
    g_running = 1;
    return 1;
}

int rebax_begin_frame(void) {
    if (!g_running) return 0;
    ps1_engine_begin(ps1_engine_context());
    return 1;
}

void rebax_end_frame(void) { ps1_engine_end(ps1_engine_context()); }
void rebax_shutdown(void) {}
void rebax_quit(void) { g_running = 0; }
rebax_image_t *rebax_image_load(const char *path) { (void)path; return NULL; }
void rebax_image_free(rebax_image_t *image) { free(image); }
int rebax_image_draw(rebax_image_t *image, float x, float y, float w, float h) { (void)image; (void)x; (void)y; (void)w; (void)h; return 0; }
