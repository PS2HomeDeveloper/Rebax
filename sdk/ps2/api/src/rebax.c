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
