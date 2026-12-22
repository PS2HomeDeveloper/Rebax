/* Rebax Engine public native API implementation. */
/* @EXPORT_LIBS: -lSDL2 -lm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL2/SDL.h>
#include "rebax.h"
#include "engine_context.h"
#include "engine_input.h"
#include "asset_image.h"
#include "rebax_project_config.h"

struct rebax_image_t { unsigned char *pixels; int width, height; SDL_Texture *texture; };
static int g_running;
static Uint64 g_previous;
static int g_frame_cap_ms;
void (*rebax_present_hook)(void);
void (*rebax_overlay_hook)(SDL_Renderer *renderer);

void rebax_log(const char *message) { if (message) SDL_Log("[rebax] %s", message); }
float rebax_delta_time(void) { return engine_context_delta_time(); }
int rebax_key_down(int key) { return key >= 0 && key < SDL_NUM_SCANCODES && engine_input_key_down((SDL_Scancode)key); }
int rebax_key_pressed(int key) { return key >= 0 && key < SDL_NUM_SCANCODES && engine_input_key_pressed((SDL_Scancode)key); }

int rebax_init(void) {
    engine_context_config_t config = { rebax_project_config.title, rebax_project_config.width, rebax_project_config.height,
        SDL_WINDOW_RESIZABLE, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC };
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_ORIENTATIONS, rebax_project_config.width >= rebax_project_config.height ? "LandscapeLeft LandscapeRight" : "Portrait PortraitUpsideDown");
    if (!engine_context_init(&config)) {
        SDL_Log("Rebax: could not create the window or renderer: %s", SDL_GetError());
        return 0;
    }
    g_running = 1;
    g_previous = SDL_GetPerformanceCounter();
    {
        SDL_RendererInfo info;
        SDL_Renderer *renderer = engine_context_get_renderer();
        g_frame_cap_ms = (renderer != NULL && SDL_GetRendererInfo(renderer, &info) == 0 &&
                          ((info.flags & SDL_RENDERER_ACCELERATED) == 0 ||
                           (info.flags & SDL_RENDERER_PRESENTVSYNC) == 0)) ? 16 : 0;
    }
    return 1;
}

int rebax_begin_frame(void) {
    SDL_Event event;
    if (!g_running) return 0;
    engine_input_begin_frame();
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) g_running = 0;
        engine_input_process_event(&event);
    }
    engine_input_poll_controllers();
    if (!g_running) return 0;
    Uint64 now = SDL_GetPerformanceCounter();
    Uint64 frequency = SDL_GetPerformanceFrequency();
    float delta_time = frequency != 0 ? (float)((double)(now - g_previous) / (double)frequency) : 0.0f;
    g_previous = now;
    if (delta_time > 0.25f) delta_time = 0.25f;
    engine_context_set_delta_time(delta_time);
    SDL_Renderer *renderer = engine_context_get_renderer();
    if (renderer == NULL) { g_running = 0; return 0; }
    if (SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) != 0 || SDL_RenderClear(renderer) != 0) { g_running = 0; return 0; }
    return 1;
}

void rebax_end_frame(void) {
    SDL_Renderer *renderer = engine_context_get_renderer();
    if (renderer != NULL && rebax_overlay_hook != NULL) rebax_overlay_hook(renderer);
    if (renderer != NULL) SDL_RenderPresent(renderer);
    if (rebax_present_hook != NULL) rebax_present_hook();
    if (g_frame_cap_ms > 0) {
        Uint64 frequency = SDL_GetPerformanceFrequency();
        if (frequency != 0) {
            Uint32 spent = (Uint32)(((SDL_GetPerformanceCounter() - g_previous) * 1000) / frequency);
            if (spent < (Uint32)g_frame_cap_ms) SDL_Delay((Uint32)g_frame_cap_ms - spent);
        }
    }
}

void rebax_shutdown(void) { engine_context_shutdown(); }
void rebax_quit(void) { g_running = 0; }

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
