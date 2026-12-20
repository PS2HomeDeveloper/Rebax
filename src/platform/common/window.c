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
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>

#include "editor/ui/font.h"
#include "editor/ui/shape_provider.h"
#include "filesystem/rebax_fs.h"
#include "filesystem/storage_paths.h"
#include "platform/common/window.h"

static SDL_Window   *g_window   = NULL;
static SDL_Renderer *g_renderer = NULL;
static SDL_GameController *g_controller = NULL;
static int g_should_close = 0;
static int g_close_requested = 0;
static int g_width  = 0;
static int g_height = 0;
static int g_inset_left = 0;
static int g_inset_top = 0;
static int g_inset_right = 0;
static int g_inset_bottom = 0;

static float g_scale = 1.0f;
static unsigned g_fade_start = 0;
static int g_last_w = 0, g_last_h = 0;
static int g_last_orientation = -1;
static SDL_Texture *g_frame_tex = NULL;
static SDL_Texture *g_old_tex = NULL;
static int g_frame_w = 0, g_frame_h = 0;
static unsigned g_flip_start = 0;
#define WINDOW_FLIP_MS 650
static int g_background = 0;
static Uint32 g_background_since = 0;
static int g_cursor_want = 0;
static int g_cursor_have = 0;
static SDL_Cursor *g_cursors[5];

static int g_user_scale_percent = 0;
static int g_refresh_frames = 0;
static unsigned g_hold_until = 0;

#if defined(__ANDROID__)
#include <jni.h>
static void reapply_immersive(void) {
    static unsigned last_call;
    SDL_DisplayMode mode;
    int ww = 0, wh = 0;
    unsigned now = SDL_GetTicks();
    if (g_window == NULL || SDL_GetCurrentDisplayMode(0, &mode) != 0) return;
    SDL_GetWindowSize(g_window, &ww, &wh);
    if (ww != mode.w || wh != mode.h) return;
    if (last_call != 0 && now - last_call < 1000u) return;
    last_call = now;
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if (env == NULL || activity == NULL) return;
    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID method = cls != NULL ? (*env)->GetStaticMethodID(env, cls, "setWindowStyle", "(Z)V") : NULL;
    if (method != NULL) (*env)->CallStaticVoidMethod(env, cls, method, JNI_TRUE);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    if (cls != NULL) (*env)->DeleteLocalRef(env, cls);
    (*env)->DeleteLocalRef(env, activity);
}
#else
#define reapply_immersive() ((void)0)
#endif

static void apply_window_size(int raw_width, int raw_height);
static int window_is_floating(void);
static void rebuild_graphics(void);
static void log_event(const char *format, ...);

static float compute_scale(int raw_height) {
    float ddpi = 0.0f;
    if (g_window == NULL || SDL_GetDisplayDPI(0, &ddpi, NULL, NULL) != 0 || ddpi <= 0.0f) return 1.0f;
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(__arm__)) || (defined(__APPLE__) && defined(__aarch64__) && !defined(__MACH__))
    float s = ddpi / 320.0f;
    if (s > 1.6f) s = 1.6f;
#else
    float s = ddpi / 144.0f;
    if (s > 3.0f) s = 3.0f;
#endif
    float limit = (float)raw_height / 480.0f;
    if (s > limit) s = limit;
    if (s < 1.0f) s = 1.0f;
    if (g_user_scale_percent > 0) {
        s = s * (float)g_user_scale_percent / 100.0f;
        if (s < 0.75f) s = 0.75f;
        if (s > 4.0f) s = 4.0f;
    }
    return s;
}

void window_set_ui_scale_percent(int percent) {
    g_user_scale_percent = percent;
    int w = 0, h = 0;
    if (g_window != NULL) SDL_GetWindowSize(g_window, &w, &h);
    if (w > 0 && h > 0) apply_window_size(w, h);
}

int window_get_scale_percent(void) {
    return (int)(g_scale * 100.0f + 0.5f);
}

static void apply_window_size(int raw_width, int raw_height) {
    g_scale = compute_scale(raw_height);
    font_set_scale(g_scale);
    shape_provider_set_scale(g_scale);
    if (g_renderer != NULL) SDL_RenderSetScale(g_renderer, g_scale, g_scale);
    int logical_width = (int)(raw_width / g_scale);
    int logical_height = (int)(raw_height / g_scale);
    g_inset_left = g_inset_right = g_inset_top = g_inset_bottom = 0;
#if defined(__ANDROID__)
    int side = logical_height / 40;
    int bottom = logical_height / 60;
    if (logical_width - 2 * side > 0 && logical_height - side - bottom > 0) {
        g_inset_left = side;
        g_inset_right = side;
        g_inset_top = side;
        g_inset_bottom = bottom;
    }
#endif
    g_width = logical_width - g_inset_left - g_inset_right;
    g_height = logical_height - g_inset_top - g_inset_bottom;
}

static int g_mouse_x = 0;
static int g_mouse_y = 0;
static int g_mouse_left_just_pressed = 0;
static int g_mouse_left_down = 0;
static int g_mouse_right_just_pressed = 0;
static int g_mouse_right_down = 0;
static int g_mouse_middle_just_pressed = 0;
static int g_mouse_middle_down = 0;
static int g_mouse_wheel_delta = 0;
static int g_pointer_touch = 0;

typedef struct {
    SDL_FingerID id;
    int x;
    int y;
    int active;
} touch_finger_t;

static touch_finger_t g_fingers[2];

static int g_mouse_delta_x = 0;
static int g_mouse_delta_y = 0;

static void track_finger(const SDL_Event *event) {
    int raw_w = 0;
    int raw_h = 0;
    int slot = -1;
    SDL_GetWindowSize(g_window, &raw_w, &raw_h);
    for (int i = 0; i < 2; i++) {
        if (g_fingers[i].active && g_fingers[i].id == event->tfinger.fingerId) slot = i;
    }
    if (event->type == SDL_FINGERUP) {
        if (slot >= 0) g_fingers[slot].active = 0;
        return;
    }
    if (slot < 0) {
        for (int i = 0; i < 2 && slot < 0; i++) {
            if (!g_fingers[i].active) slot = i;
        }
    }
    if (slot < 0) return;
    g_fingers[slot].id = event->tfinger.fingerId;
    g_fingers[slot].active = 1;
    g_fingers[slot].x = (int)(event->tfinger.x * (float)raw_w / g_scale) - g_inset_left;
    g_fingers[slot].y = (int)(event->tfinger.y * (float)raw_h / g_scale) - g_inset_top;
}

static Uint32 g_last_frame_ticks = 0;
static float g_delta_time = 0.0f;

static char g_text_input_buffer[64] = "";
static int g_text_input_wanted = 0;
static int g_text_input_request = 0;
static int g_text_input_idle = 0;
static int g_text_input_suppressed = 0;

static int g_key_backspace = 0;
static int g_key_delete    = 0;
static int g_key_left      = 0;
static int g_key_right     = 0;
static int g_key_home      = 0;
static int g_key_end       = 0;
static int g_key_copy      = 0;
static int g_key_paste     = 0;
static int g_key_cut       = 0;
static int g_key_enter     = 0;
static int g_key_up        = 0;
static int g_key_down      = 0;
static int g_key_tab       = 0;
static int g_key_save      = 0;
static int g_key_save_all  = 0;
static int g_key_comment   = 0;
static int g_key_undo = 0, g_key_redo = 0, g_key_select_all = 0;
static int g_key_f         = 0;
static int g_key_escape    = 0;
static unsigned char g_key_events[64];
static int g_raw_keys_on;
static int g_rebuild_pending;
static unsigned g_follow_at[2];
static unsigned g_probe_until;
static unsigned g_probe_last;
static int g_raw_key_head;
static int g_raw_key_tail;
static short g_raw_key_codes[64];
static unsigned char g_raw_key_down[64];

static void raw_key_push(int scancode, int down) {
    int next = (g_raw_key_head + 1) % 64;
    if (next == g_raw_key_tail) return;
    g_raw_key_codes[g_raw_key_head] = (short)scancode;
    g_raw_key_down[g_raw_key_head] = (unsigned char)down;
    g_raw_key_head = next;
}
static int g_virtual_mods = 0;

#if defined(__ANDROID__)
#define REBAX_WINDOW_EXTRA_FLAGS SDL_WINDOW_FULLSCREEN_DESKTOP
#else
#define REBAX_WINDOW_EXTRA_FLAGS 0
#endif


static int g_vsync_active = 1;

static SDL_Renderer *create_renderer(SDL_Window *window) {
    static const Uint32 attempts[] = {
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC,
        SDL_RENDERER_ACCELERATED,
        SDL_RENDERER_SOFTWARE
    };
    SDL_Renderer *renderer = NULL;
    for (size_t i = 0; i < sizeof(attempts) / sizeof(attempts[0]) && renderer == NULL; i++) {
        renderer = SDL_CreateRenderer(window, -1, attempts[i]);
    }
    if (renderer != NULL) {
        SDL_RendererInfo info;
        if (SDL_GetRendererInfo(renderer, &info) == 0) {
            g_vsync_active = (info.flags & SDL_RENDERER_ACCELERATED) != 0 && (info.flags & SDL_RENDERER_PRESENTVSYNC) != 0;
            SDL_Log("Rebax: drawing with %s (%s)", info.name,
                    (info.flags & SDL_RENDERER_ACCELERATED) ? "graphics card" : "processor");
        }
    }
    return renderer;
}

int window_init(const char *title, int width, int height) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 0;
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
#if defined(__ANDROID__)
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
#endif
    g_window = SDL_CreateWindow(
        title,
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        width, height,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | REBAX_WINDOW_EXTRA_FLAGS
    );
    if (g_window == NULL) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 0;
    }

    g_renderer = create_renderer(g_window);
    if (g_renderer == NULL) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(g_window);
        SDL_Quit();
        return 0;
    }

    {
        SDL_RendererInfo info;
        if (SDL_GetRendererInfo(g_renderer, &info) == 0) log_event("start: renderer=%s", info.name);
    }
    apply_window_size(width, height);
    g_controller = SDL_NumJoysticks() > 0 && SDL_IsGameController(0) ? SDL_GameControllerOpen(0) : NULL;
    g_should_close = 0;
    g_last_frame_ticks = SDL_GetTicks();
    return 1;
}

int window_close_requested(void) {
    int v = g_close_requested;
    g_close_requested = 0;
    return v;
}

void window_confirm_close(void) {
    g_should_close = 1;
}

int window_should_close(void) {
    return g_should_close;
}


static void release_frame_textures(void) {
    if (g_renderer != NULL) SDL_SetRenderTarget(g_renderer, NULL);
    if (g_frame_tex != NULL) { SDL_DestroyTexture(g_frame_tex); g_frame_tex = NULL; }
    if (g_old_tex != NULL) { SDL_DestroyTexture(g_old_tex); g_old_tex = NULL; }
    g_flip_start = 0;
}

static SDL_Texture *make_frame_texture(int w, int h) {
    SDL_Texture *tex = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, w, h);
    if (tex != NULL) SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_NONE);
    return tex;
}

static void bind_frame_target(void) {
#if defined(__ANDROID__)
    if (g_renderer == NULL) return;
    SDL_SetRenderTarget(g_renderer, NULL);
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(g_renderer, &w, &h);
    if (g_frame_tex != NULL && (w != g_frame_w || h != g_frame_h)) release_frame_textures();
    if (g_frame_tex == NULL && w > 0 && h > 0) {
        g_frame_tex = make_frame_texture(w, h);
        g_frame_w = w;
        g_frame_h = h;
    }
    if (g_frame_tex != NULL) {
        SDL_SetRenderTarget(g_renderer, g_frame_tex);
        SDL_RenderSetViewport(g_renderer, NULL);
        SDL_RenderSetClipRect(g_renderer, NULL);
        SDL_RenderSetScale(g_renderer, g_scale, g_scale);
    }
#endif
}

static void start_flip_animation(void) {
    if (g_frame_tex == NULL) return;
    if (g_old_tex == NULL) g_old_tex = make_frame_texture(g_frame_w, g_frame_h);
    if (g_old_tex == NULL) return;
    SDL_SetTextureBlendMode(g_old_tex, SDL_BLENDMODE_BLEND);
    SDL_SetRenderTarget(g_renderer, g_old_tex);
    SDL_RenderSetViewport(g_renderer, NULL);
    SDL_RenderSetClipRect(g_renderer, NULL);
    SDL_RenderSetScale(g_renderer, 1.0f, 1.0f);
    SDL_RenderCopy(g_renderer, g_frame_tex, NULL, NULL);
    SDL_SetRenderTarget(g_renderer, NULL);
    SDL_RenderSetScale(g_renderer, g_scale, g_scale);
    g_flip_start = SDL_GetTicks();
}

static int is_flip(int from, int to) {
    return (from == 1 && to == 2) || (from == 2 && to == 1) || (from == 3 && to == 4) || (from == 4 && to == 3);
}

static void note_orientation(int orientation) {
    if (orientation == g_last_orientation) return;
    int previous = g_last_orientation;
    g_last_orientation = orientation;
    if (previous < 0) return;
    if (is_flip(previous, orientation) && g_frame_tex != NULL) start_flip_animation();
    else g_fade_start = SDL_GetTicks();
}

static void begin_frame_area(void) {
    if (g_renderer == NULL) return;
    if (g_inset_left == 0 && g_inset_top == 0 && g_inset_right == 0 && g_inset_bottom == 0) return;
    SDL_RenderSetViewport(g_renderer, NULL);
    SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
    SDL_RenderClear(g_renderer);
    SDL_Rect safe_area = { g_inset_left, g_inset_top, g_width, g_height };
    SDL_RenderSetViewport(g_renderer, &safe_area);
}


static FILE *g_event_log;
static int g_event_log_lines;
static int g_event_log_failed;

static void log_event(const char *format, ...) {
    if (g_event_log_failed || g_event_log_lines >= 3000) return;
    if (g_event_log == NULL) {
        const char *dir = rebax_logs_dir();
        if (dir == NULL || dir[0] == '\0') return;
        rebax_fs_mkdir_p(dir);
        char path[1200];
        snprintf(path, sizeof(path), "%s/window_events.log", dir);
        g_event_log = fopen(path, "w");
        if (g_event_log == NULL) {
            g_event_log_failed = 1;
            return;
        }
    }
    va_list args;
    va_start(args, format);
    fprintf(g_event_log, "%8u  ", (unsigned)SDL_GetTicks());
    vfprintf(g_event_log, format, args);
    fputc('\n', g_event_log);
    va_end(args);
    fflush(g_event_log);
    g_event_log_lines++;
}

static const char *window_event_name(int id) {
    switch (id) {
        case SDL_WINDOWEVENT_SHOWN: return "shown";
        case SDL_WINDOWEVENT_HIDDEN: return "hidden";
        case SDL_WINDOWEVENT_EXPOSED: return "exposed";
        case SDL_WINDOWEVENT_MOVED: return "moved";
        case SDL_WINDOWEVENT_RESIZED: return "resized";
        case SDL_WINDOWEVENT_SIZE_CHANGED: return "size-changed";
        case SDL_WINDOWEVENT_MINIMIZED: return "minimized";
        case SDL_WINDOWEVENT_MAXIMIZED: return "maximized";
        case SDL_WINDOWEVENT_RESTORED: return "restored";
        case SDL_WINDOWEVENT_ENTER: return "enter";
        case SDL_WINDOWEVENT_LEAVE: return "leave";
        case SDL_WINDOWEVENT_FOCUS_GAINED: return "focus-gained";
        case SDL_WINDOWEVENT_FOCUS_LOST: return "focus-lost";
        case SDL_WINDOWEVENT_CLOSE: return "close";
        default: return "other";
    }
}

static int window_is_visible(void) {
    if (g_window == NULL) return 0;
    Uint32 flags = SDL_GetWindowFlags(g_window);
    return (flags & SDL_WINDOW_SHOWN) != 0 && (flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) == 0;
}

void window_poll_events(void) {
    Uint32 now_ticks = SDL_GetTicks();
    g_delta_time = (float)(now_ticks - g_last_frame_ticks) / 1000.0f;
    g_last_frame_ticks = now_ticks;

    g_cursor_want = 0;
    g_mouse_left_just_pressed = 0;
    g_mouse_right_just_pressed = 0;
    g_mouse_middle_just_pressed = 0;
    g_mouse_wheel_delta = 0;
    g_mouse_delta_x = 0;
    g_mouse_delta_y = 0;
    g_text_input_buffer[0] = '\0';
    g_key_backspace = g_key_delete = g_key_left = g_key_right = 0;
    g_key_home = g_key_end = g_key_copy = g_key_paste = g_key_cut = 0;
    g_key_enter = g_key_up = g_key_down = g_key_tab = g_key_save = g_key_save_all = g_key_comment = 0;
    g_key_undo = g_key_redo = g_key_select_all = 0;
    g_key_f = 0;
    g_key_escape = 0;
    memset(g_key_events, 0, sizeof(g_key_events));

    if (g_window != NULL) {
        int w = 0, h = 0;
        SDL_GetWindowSize(g_window, &w, &h);
        if (w > 0 && h > 0) apply_window_size(w, h);
    }

    if (g_text_input_wanted && !SDL_IsTextInputActive()) {
        g_text_input_suppressed = 1;
        g_text_input_wanted = 0;
        g_text_input_request = 0;
    }
    if (g_text_input_request) {
        g_text_input_idle = 0;
        if (!SDL_IsTextInputActive()) SDL_StartTextInput();
        g_text_input_wanted = 1;
    } else {
        if (++g_text_input_idle >= 3 && SDL_IsTextInputActive()) SDL_StopTextInput();
        if (g_text_input_idle >= 3) g_text_input_wanted = 0;
    }
    g_text_input_request = 0;

    if (g_background) SDL_Delay(50);

    {
        note_orientation((int)SDL_GetDisplayOrientation(0));
    }

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (g_raw_keys_on && (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) && event.key.repeat == 0) {
            raw_key_push((int)event.key.keysym.scancode, event.type == SDL_KEYDOWN);
        }
        if (event.type == SDL_DISPLAYEVENT && event.display.event == SDL_DISPLAYEVENT_ORIENTATION) note_orientation((int)SDL_GetDisplayOrientation(0));
        if (event.type == SDL_WINDOWEVENT) {
            log_event("window %s %d %d (background=%d visible=%d)", window_event_name(event.window.event), event.window.data1, event.window.data2, g_background, window_is_visible());
            if (g_window != NULL && g_renderer != NULL && (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                event.window.event == SDL_WINDOWEVENT_RESTORED || event.window.event == SDL_WINDOWEVENT_EXPOSED)) {
                int ww = 0, wh = 0, ow = 0, oh = 0;
                SDL_GetWindowSize(g_window, &ww, &wh);
                SDL_GetRendererOutputSize(g_renderer, &ow, &oh);
                log_event("sizes: window=%dx%d output=%dx%d logical=%dx%d scale=%.3f", ww, wh, ow, oh, g_width, g_height, (double)g_scale);
            }
            if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED || event.window.event == SDL_WINDOWEVENT_RESTORED) reapply_immersive();
            if (event.window.event == SDL_WINDOWEVENT_RESTORED && window_is_floating()) {
                unsigned t0 = SDL_GetTicks();
                g_follow_at[0] = t0 + 250u;
                g_follow_at[1] = t0 + 1000u;
                g_probe_until = t0 + 5000u;
            }
            if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) g_hold_until = 0;
            if (event.window.event == SDL_WINDOWEVENT_SHOWN || event.window.event == SDL_WINDOWEVENT_EXPOSED ||
                event.window.event == SDL_WINDOWEVENT_RESTORED || event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED ||
                event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                if (g_background && window_is_visible()) {
                    log_event("background flag cleared by window event");
                    g_background = 0;
                    g_hold_until = 0;
                    release_frame_textures();
                }
                g_refresh_frames = 30;
            }
        } else if (event.type >= SDL_APP_TERMINATING && event.type <= SDL_APP_DIDENTERFOREGROUND) {
            log_event("app event %d (background=%d)", (int)event.type, g_background);
        } else if (event.type == SDL_RENDER_DEVICE_RESET || event.type == SDL_RENDER_TARGETS_RESET) {
            log_event("render reset %d", (int)event.type);
        }
        if (event.type == SDL_QUIT) {
            g_close_requested = 1;
        } else if (event.type == SDL_WINDOWEVENT
                   && (event.window.event == SDL_WINDOWEVENT_RESIZED
                       || event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)) {
            if (event.window.data1 != g_last_w || event.window.data2 != g_last_h) {
                if (g_last_w != 0) g_fade_start = SDL_GetTicks();
                g_last_w = event.window.data1;
                g_last_h = event.window.data2;
            }
            apply_window_size(event.window.data1, event.window.data2);
            g_refresh_frames = 30;
        } else if (event.type == SDL_APP_WILLENTERBACKGROUND) {
            g_background = 1;
            g_background_since = SDL_GetTicks();
        } else if (event.type == SDL_RENDER_DEVICE_RESET || event.type == SDL_RENDER_TARGETS_RESET) {
            if (event.type == SDL_RENDER_DEVICE_RESET) g_rebuild_pending = 1;
            else release_frame_textures();
            g_refresh_frames = 30;
        } else if (event.type == SDL_APP_DIDENTERFOREGROUND) {
            g_refresh_frames = 30;
            reapply_immersive();
            g_hold_until = window_is_floating() ? 0 : SDL_GetTicks() + 400;
            int raw_w = 0, raw_h = 0;
            g_background = 0;
            SDL_GetWindowSize(g_window, &raw_w, &raw_h);
            if (raw_w > 0 && raw_h > 0) apply_window_size(raw_w, raw_h);
            g_mouse_left_down = g_mouse_right_down = g_mouse_middle_down = 0;
            g_mouse_left_just_pressed = g_mouse_right_just_pressed = g_mouse_middle_just_pressed = 0;
            g_last_frame_ticks = SDL_GetTicks();
            g_delta_time = 0.0f;
        } else if (event.type == SDL_FINGERDOWN || event.type == SDL_FINGERMOTION ||
                   event.type == SDL_FINGERUP) {
            track_finger(&event);
        } else if (event.type == SDL_MOUSEBUTTONDOWN) {
            g_pointer_touch = event.button.which == SDL_TOUCH_MOUSEID;
            g_text_input_suppressed = 0;
            if (event.button.button == SDL_BUTTON_LEFT) {
                g_mouse_left_just_pressed = 1;
                g_mouse_left_down = 1;
            } else if (event.button.button == SDL_BUTTON_RIGHT) {
                g_mouse_right_just_pressed = 1;
                g_mouse_right_down = 1;
            } else if (event.button.button == SDL_BUTTON_MIDDLE) {
                g_mouse_middle_just_pressed = 1;
                g_mouse_middle_down = 1;
            }
        } else if (event.type == SDL_MOUSEBUTTONUP) {
            if (event.button.button == SDL_BUTTON_LEFT) {
                g_mouse_left_down = 0;
            } else if (event.button.button == SDL_BUTTON_RIGHT) {
                g_mouse_right_down = 0;
            } else if (event.button.button == SDL_BUTTON_MIDDLE) {
                g_mouse_middle_down = 0;
            }
        } else if (event.type == SDL_MOUSEWHEEL) {
            g_mouse_wheel_delta += event.wheel.y;
        } else if (event.type == SDL_MOUSEMOTION) {
            g_pointer_touch = event.motion.which == SDL_TOUCH_MOUSEID;
            g_mouse_x = (int)(event.motion.x / g_scale) - g_inset_left;
            g_mouse_y = (int)(event.motion.y / g_scale) - g_inset_top;
            if (g_mouse_x < 0) g_mouse_x = 0;
            if (g_mouse_y < 0) g_mouse_y = 0;
            if (g_mouse_x >= g_width) g_mouse_x = g_width - 1;
            if (g_mouse_y >= g_height) g_mouse_y = g_height - 1;
            g_mouse_delta_x += (int)(event.motion.xrel / g_scale);
            g_mouse_delta_y += (int)(event.motion.yrel / g_scale);
        } else if (event.type == SDL_TEXTINPUT) {
            if ((g_virtual_mods & WINDOW_MOD_CTRL) && event.text.text[0] != '\0' && event.text.text[1] == '\0') {
                int c = event.text.text[0];
                int lower = (c >= 'A' && c <= 'Z') ? c + 32 : c;
                int shift = (g_virtual_mods & WINDOW_MOD_SHIFT) != 0;
                int handled = 1;
                switch (lower) {
                    case 'c': g_key_copy = 1; break;
                    case 'v': g_key_paste = 1; break;
                    case 'x': g_key_cut = 1; break;
                    case 's': if (shift) g_key_save_all = 1; else g_key_save = 1; break;
                    case 'z': if (shift) g_key_redo = 1; else g_key_undo = 1; break;
                    case 'y': g_key_redo = 1; break;
                    case 'a': g_key_select_all = 1; break;
                    case 'f': g_key_f = 1; break;
                    case '/': g_key_comment = 1; break;
                    default: handled = (lower >= 'a' && lower <= 'z'); break;
                }
                if (handled) {
                    if (lower >= 'a' && lower <= 'z') g_key_events[WINDOW_KEY_LETTER(lower)] = (unsigned char)(1 | (g_virtual_mods & (WINDOW_MOD_CTRL | WINDOW_MOD_SHIFT | WINDOW_MOD_ALT)));
                    g_virtual_mods = 0;
                    continue;
                }
            }
            strncat(g_text_input_buffer, event.text.text,
                    sizeof(g_text_input_buffer) - strlen(g_text_input_buffer) - 1);
        } else if (event.type == SDL_KEYDOWN) {
            int ctrl = (event.key.keysym.mod & (KMOD_LCTRL | KMOD_RCTRL)) != 0;
            {
                int slot = 0;
                SDL_Keycode sym = event.key.keysym.sym;
                switch (sym) {
                    case SDLK_PAGEUP: slot = WINDOW_KEY_PAGE_UP; break;
                    case SDLK_PAGEDOWN: slot = WINDOW_KEY_PAGE_DOWN; break;
                    case SDLK_HOME: slot = WINDOW_KEY_HOME; break;
                    case SDLK_END: slot = WINDOW_KEY_END; break;
                    case SDLK_UP: slot = WINDOW_KEY_UP; break;
                    case SDLK_DOWN: slot = WINDOW_KEY_DOWN; break;
                    case SDLK_LEFT: slot = WINDOW_KEY_LEFT; break;
                    case SDLK_RIGHT: slot = WINDOW_KEY_RIGHT; break;
                    case SDLK_RETURN: case SDLK_KP_ENTER: slot = WINDOW_KEY_ENTER; break;
                    case SDLK_ESCAPE: slot = WINDOW_KEY_ESCAPE; break;
                    case SDLK_TAB: slot = WINDOW_KEY_TAB; break;
                    case SDLK_SPACE: slot = WINDOW_KEY_SPACE; break;
                    case SDLK_F3: slot = WINDOW_KEY_F3; break;
                    case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_PLUS: slot = WINDOW_KEY_EQUALS; break;
                    case SDLK_MINUS: case SDLK_KP_MINUS: slot = WINDOW_KEY_MINUS; break;
                    case SDLK_0: case SDLK_KP_0: slot = WINDOW_KEY_ZERO; break;
                    case SDLK_BACKSPACE: slot = WINDOW_KEY_BACKSPACE; break;
                    case SDLK_DELETE: slot = WINDOW_KEY_DELETE; break;
                    default:
                        if (sym >= 'a' && sym <= 'z') slot = WINDOW_KEY_LETTER((int)sym);
                        break;
                }
                if (slot > 0 && slot < (int)sizeof(g_key_events)) {
                    unsigned mods = event.key.keysym.mod;
                    g_key_events[slot] = (unsigned char)(1 | ((mods & (KMOD_CTRL | KMOD_GUI)) ? WINDOW_MOD_CTRL : 0) |
                                                         ((mods & KMOD_SHIFT) ? WINDOW_MOD_SHIFT : 0) |
                                                         ((mods & KMOD_ALT) ? WINDOW_MOD_ALT : 0));
                }
            }
            switch (event.key.keysym.sym) {
                case SDLK_BACKSPACE: g_key_backspace = 1; break;
                case SDLK_RETURN: case SDLK_KP_ENTER: g_key_enter = 1; break;
                case SDLK_UP:      g_key_up = 1; break;
                case SDLK_DOWN:    g_key_down = 1; break;
                case SDLK_TAB:     g_key_tab = 1; break;
                case SDLK_SLASH:   if (ctrl) g_key_comment = 1; break;
                case SDLK_KP_DIVIDE: if (ctrl) g_key_comment = 1; break;
                case SDLK_DELETE:    g_key_delete    = 1; break;
                case SDLK_LEFT:      g_key_left      = 1; break;
                case SDLK_RIGHT:     g_key_right     = 1; break;
                case SDLK_HOME:      g_key_home      = 1; break;
                case SDLK_END:       g_key_end       = 1; break;
                case SDLK_c: if (ctrl) g_key_copy  = 1; break;
                case SDLK_v: if (ctrl) g_key_paste = 1; break;
                case SDLK_x: if (ctrl) g_key_cut   = 1; break;
                case SDLK_s: if (ctrl) { if (event.key.keysym.mod & KMOD_SHIFT) g_key_save_all = 1; else g_key_save = 1; } break;
                case SDLK_z: if (ctrl) { if (SDL_GetModState() & KMOD_SHIFT) g_key_redo = 1; else g_key_undo = 1; } break;
                case SDLK_y: if (ctrl) g_key_redo = 1; break;
                case SDLK_a: if (ctrl) g_key_select_all = 1; break;
                case SDLK_f: g_key_f = 1; break;
                case SDLK_ESCAPE: g_key_escape = 1; break;
                default: break;
            }
        }
    }
    if (g_rebuild_pending) {
        static unsigned last_try;
        unsigned now = SDL_GetTicks();
        if (last_try == 0 || now - last_try >= 150u) {
            last_try = now;
            g_rebuild_pending = 0;
            rebuild_graphics();
        }
    }
    if (g_renderer != NULL) {
        unsigned now = SDL_GetTicks();
        for (int i = 0; i < 2; i++) {
            if (g_follow_at[i] != 0 && (int)(now - g_follow_at[i]) >= 0) {
                g_follow_at[i] = 0;
                if (window_is_floating() && !g_background) {
                    log_event("extra rebuild %d", i + 1);
                    rebuild_graphics();
                }
                break;
            }
        }
    }
    if (g_renderer == NULL) return;
    bind_frame_target();
    begin_frame_area();
}

void window_clear(unsigned char r, unsigned char g, unsigned char b) {
    if (g_refresh_frames > 0) {
        SDL_Rect probe = { 0, 0, 1, 1 };
        SDL_RenderSetViewport(g_renderer, &probe);
        SDL_RenderSetClipRect(g_renderer, NULL);
        SDL_SetRenderDrawColor(g_renderer, r, g, b, 255);
        SDL_RenderDrawPoint(g_renderer, 0, 0);
        SDL_RenderSetViewport(g_renderer, NULL);
        SDL_RenderSetScale(g_renderer, g_scale, g_scale);
        SDL_RenderClear(g_renderer);
    }
    if (g_inset_left != 0 || g_inset_top != 0 || g_inset_right != 0 || g_inset_bottom != 0) {
        SDL_RenderSetViewport(g_renderer, NULL);
        SDL_SetRenderDrawColor(g_renderer, r, g, b, 255);
        SDL_RenderClear(g_renderer);
        SDL_Rect safe_area = { g_inset_left, g_inset_top, g_width, g_height };
        SDL_RenderSetViewport(g_renderer, &safe_area);
        SDL_SetRenderDrawColor(g_renderer, r, g, b, 255);
        SDL_RenderFillRect(g_renderer, NULL);
        return;
    }
    SDL_SetRenderDrawColor(g_renderer, r, g, b, 255);
    SDL_RenderClear(g_renderer);
}

void window_fill_rect(int x, int y, int w, int h,
                       unsigned char r, unsigned char g, unsigned char b) {
    SDL_Rect rect = { x, y, w, h };
    SDL_SetRenderDrawColor(g_renderer, r, g, b, 255);
    SDL_RenderFillRect(g_renderer, &rect);
}

void window_fill_rect_alpha(int x, int y, int w, int h,
                            unsigned char r, unsigned char g, unsigned char b, unsigned char a) {
    SDL_Rect rect = { x, y, w, h };
    SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(g_renderer, r, g, b, a);
    SDL_RenderFillRect(g_renderer, &rect);
    SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_NONE);
}

void window_set_cursor(int kind) {
    if (kind >= 0 && kind < 5) g_cursor_want = kind;
}

static void apply_cursor(void) {
#if !defined(__ANDROID__)
    static const SDL_SystemCursor ids[5] = { SDL_SYSTEM_CURSOR_ARROW, SDL_SYSTEM_CURSOR_SIZEWE, SDL_SYSTEM_CURSOR_SIZENS, SDL_SYSTEM_CURSOR_IBEAM, SDL_SYSTEM_CURSOR_HAND };
    if (g_cursor_want == g_cursor_have) return;
    if (g_cursors[g_cursor_want] == NULL) g_cursors[g_cursor_want] = SDL_CreateSystemCursor(ids[g_cursor_want]);
    if (g_cursors[g_cursor_want] != NULL) SDL_SetCursor(g_cursors[g_cursor_want]);
    g_cursor_have = g_cursor_want;
#endif
}

struct window_texture {
    SDL_Texture *sdl_texture;
    int has_color;
    unsigned char cr, cg, cb;
    int is_text;
    int width, height;
    int streaming;
    int scale_mode;
    unsigned char *backup;
    struct window_texture *prev, *next;
};

static window_texture_t *g_textures;

static void texture_register(window_texture_t *tex) {
    tex->prev = NULL;
    tex->next = g_textures;
    if (g_textures != NULL) g_textures->prev = tex;
    g_textures = tex;
}

static void texture_unregister(window_texture_t *tex) {
    if (tex->prev != NULL) tex->prev->next = tex->next;
    else if (g_textures == tex) g_textures = tex->next;
    if (tex->next != NULL) tex->next->prev = tex->prev;
    tex->prev = tex->next = NULL;
}

static unsigned char g_text_r = 255, g_text_g = 255, g_text_b = 255;

void window_set_text_color(unsigned char r, unsigned char g, unsigned char b) {
    g_text_r = r;
    g_text_g = g;
    g_text_b = b;
}

struct window_render_target {
    SDL_Texture *texture;
    int width;
    int height;
    int nearest;
    struct window_render_target *prev, *next;
};

static window_render_target_t *g_targets;

window_render_target_t *window_create_render_target(int width, int height,
                                                     int nearest_filter) {
    window_render_target_t *target;
    SDL_Texture *texture;
    if (g_renderer == NULL || width <= 0 || height <= 0) return NULL;
    texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_RGBA8888,
                                SDL_TEXTUREACCESS_TARGET, width, height);
    if (texture == NULL) return NULL;
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture, nearest_filter ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
    target = (window_render_target_t *)calloc(1, sizeof(*target));
    if (target == NULL) {
        SDL_DestroyTexture(texture);
        return NULL;
    }
    target->texture = texture;
    target->width = width;
    target->height = height;
    target->nearest = nearest_filter;
    target->next = g_targets;
    if (g_targets != NULL) g_targets->prev = target;
    g_targets = target;
    return target;
}

void window_destroy_render_target(window_render_target_t *target) {
    if (target == NULL) return;
    if (target->prev != NULL) target->prev->next = target->next;
    else if (g_targets == target) g_targets = target->next;
    if (target->next != NULL) target->next->prev = target->prev;
    if (target->texture != NULL) SDL_DestroyTexture(target->texture);
    free(target);
}

int window_begin_render_target(window_render_target_t *target) {
    if (target == NULL || g_renderer == NULL) return 0;
    if (SDL_SetRenderTarget(g_renderer, target->texture) != 0) return 0;
    SDL_RenderSetViewport(g_renderer, NULL);
    SDL_RenderSetScale(g_renderer, 1.0f, 1.0f);
    SDL_RenderSetClipRect(g_renderer, NULL);
    return 1;
}

void window_end_render_target(void) {
    if (g_renderer == NULL) return;
    SDL_SetRenderTarget(g_renderer, g_frame_tex);
    SDL_RenderSetScale(g_renderer, g_scale, g_scale);
    if (g_frame_tex != NULL && (g_inset_left != 0 || g_inset_top != 0 || g_inset_right != 0 || g_inset_bottom != 0)) {
        SDL_Rect safe_area = { g_inset_left, g_inset_top, g_width, g_height };
        SDL_RenderSetViewport(g_renderer, &safe_area);
    }
}

void window_draw_render_target(window_render_target_t *target,
                               int x, int y, int width, int height,
                               int nearest_filter) {
    SDL_Rect destination;
    SDL_ScaleMode old_mode;
    if (target == NULL || target->texture == NULL || g_renderer == NULL) return;
    old_mode = SDL_ScaleModeLinear;
    SDL_GetTextureScaleMode(target->texture, &old_mode);
    SDL_SetTextureScaleMode(target->texture,
                            nearest_filter ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
    destination.x = x;
    destination.y = y;
    destination.w = width;
    destination.h = height;
    SDL_RenderCopy(g_renderer, target->texture, NULL, &destination);
    SDL_SetTextureScaleMode(target->texture, old_mode);
}

void window_texture_set_linear(window_texture_t *tex) {
    if (tex != NULL) {
        tex->scale_mode = SDL_ScaleModeLinear;
        SDL_SetTextureScaleMode(tex->sdl_texture, SDL_ScaleModeLinear);
    }
}

void window_texture_set_modulate(window_texture_t *tex, unsigned char r, unsigned char g, unsigned char b) {
    if (tex != NULL) SDL_SetTextureColorMod(tex->sdl_texture, r, g, b);
}

void window_texture_set_nearest(window_texture_t *tex) {
    if (tex != NULL) {
        tex->scale_mode = SDL_ScaleModeNearest;
        SDL_SetTextureScaleMode(tex->sdl_texture, SDL_ScaleModeNearest);
    }
}

float window_get_render_scale(void) {
    return g_scale;
}

window_texture_t *window_create_texture(const unsigned char *rgba_pixels,
                                         int width, int height) {
    SDL_Texture *sdl_tex = SDL_CreateTexture(
        g_renderer, SDL_PIXELFORMAT_RGBA32,
        SDL_TEXTUREACCESS_STATIC, width, height
    );
    if (sdl_tex == NULL) {
        fprintf(stderr, "SDL_CreateTexture failed: %s\n", SDL_GetError());
        return NULL;
    }
    SDL_SetTextureBlendMode(sdl_tex, SDL_BLENDMODE_BLEND);
    SDL_UpdateTexture(sdl_tex, NULL, rgba_pixels, width * 4);

    window_texture_t *tex = (window_texture_t *)calloc(1, sizeof(window_texture_t));
    if (tex == NULL) {
        SDL_DestroyTexture(sdl_tex);
        return NULL;
    }
    tex->sdl_texture = sdl_tex;
    tex->width = width;
    tex->height = height;
    tex->scale_mode = -1;
#if defined(__ANDROID__) || defined(REBAX_KEEP_TEXTURE_BACKUP)
    tex->backup = (unsigned char *)malloc((size_t)width * (size_t)height * 4u);
    if (tex->backup != NULL) memcpy(tex->backup, rgba_pixels, (size_t)width * (size_t)height * 4u);
#endif
    texture_register(tex);
    return tex;
}

window_texture_t *window_create_text_texture(const unsigned char *rgba_pixels,
                                              int width, int height) {
    window_texture_t *tex = window_create_texture(rgba_pixels, width, height);
    if (tex != NULL) tex->is_text = 1;
    return tex;
}

window_texture_t *window_create_label_texture(const unsigned char *rgba_pixels,
                                               int width, int height,
                                               unsigned char fill_r, unsigned char fill_g,
                                               unsigned char fill_b) {
    window_texture_t *tex = window_create_texture(rgba_pixels, width, height);
    int luma = (fill_r * 299 + fill_g * 587 + fill_b * 114) / 1000;
    if (tex == NULL) return NULL;
    tex->has_color = 1;
    if (luma > 150) {
        tex->cr = 20;
        tex->cg = 22;
        tex->cb = 28;
    } else {
        tex->cr = tex->cg = tex->cb = 255;
    }
    return tex;
}

static void apply_default_color(window_texture_t *tex) {
    if (tex->has_color) SDL_SetTextureColorMod(tex->sdl_texture, tex->cr, tex->cg, tex->cb);
    else if (tex->is_text) SDL_SetTextureColorMod(tex->sdl_texture, g_text_r, g_text_g, g_text_b);
}

static void reset_default_color(window_texture_t *tex) {
    if (tex->has_color || tex->is_text) SDL_SetTextureColorMod(tex->sdl_texture, 255, 255, 255);
}

void window_draw_texture(window_texture_t *tex, int x, int y, int w, int h) {
    if (tex == NULL) return;
    SDL_Rect dst = { x, y, w, h };
    apply_default_color(tex);
    SDL_RenderCopy(g_renderer, tex->sdl_texture, NULL, &dst);
    reset_default_color(tex);
}

void window_draw_texture_tinted(window_texture_t *tex, int x, int y, int w, int h,
                                 unsigned char r, unsigned char g, unsigned char b) {
    if (tex == NULL) return;
    SDL_SetTextureColorMod(tex->sdl_texture, r, g, b);
    SDL_Rect dst = { x, y, w, h };
    SDL_RenderCopy(g_renderer, tex->sdl_texture, NULL, &dst);
    SDL_SetTextureColorMod(tex->sdl_texture, 255, 255, 255);
}

void window_draw_texture_tinted_alpha(window_texture_t *tex, int x, int y, int w, int h,
                                      unsigned char r, unsigned char g, unsigned char b, unsigned char a) {
    if (tex == NULL) return;
    SDL_SetTextureColorMod(tex->sdl_texture, r, g, b);
    SDL_SetTextureAlphaMod(tex->sdl_texture, a);
    SDL_Rect dst = { x, y, w, h };
    SDL_RenderCopy(g_renderer, tex->sdl_texture, NULL, &dst);
    SDL_SetTextureColorMod(tex->sdl_texture, 255, 255, 255);
    SDL_SetTextureAlphaMod(tex->sdl_texture, 255);
}

void window_draw_texture_region(window_texture_t *tex,
                                 int src_x, int src_y, int src_w, int src_h,
                                 int dst_x, int dst_y, int dst_w, int dst_h) {
    if (tex == NULL) return;
    SDL_Rect src = { src_x, src_y, src_w, src_h };
    SDL_Rect dst = { dst_x, dst_y, dst_w, dst_h };
    SDL_RenderCopy(g_renderer, tex->sdl_texture, &src, &dst);
}

void window_draw_texture_region_tinted(window_texture_t *tex,
                                        int src_x, int src_y, int src_w, int src_h,
                                        int dst_x, int dst_y, int dst_w, int dst_h,
                                        unsigned char r, unsigned char g, unsigned char b) {
    if (tex == NULL) return;
    SDL_SetTextureColorMod(tex->sdl_texture, r, g, b);
    SDL_Rect src = { src_x, src_y, src_w, src_h };
    SDL_Rect dst = { dst_x, dst_y, dst_w, dst_h };
    SDL_RenderCopy(g_renderer, tex->sdl_texture, &src, &dst);
    SDL_SetTextureColorMod(tex->sdl_texture, 255, 255, 255);
}

void window_draw_texture_region_rotated(window_texture_t *tex,
                                         int src_x, int src_y, int src_w, int src_h,
                                         int dst_x, int dst_y, int dst_w, int dst_h,
                                         double angle_degrees) {
    if (tex == NULL) return;
    SDL_Rect src = { src_x, src_y, src_w, src_h };
    SDL_Rect dst = { dst_x, dst_y, dst_w, dst_h };
    SDL_RenderCopyEx(g_renderer, tex->sdl_texture, &src, &dst,
                      angle_degrees, NULL, SDL_FLIP_NONE);
}

window_texture_t *window_create_streaming_texture(int width, int height) {
    SDL_Texture *sdl_tex = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_RGB888,
                                             SDL_TEXTUREACCESS_STREAMING, width, height);
    if (sdl_tex == NULL) return NULL;
    window_texture_t *tex = (window_texture_t *)calloc(1, sizeof(window_texture_t));
    if (tex == NULL) {
        SDL_DestroyTexture(sdl_tex);
        return NULL;
    }
    tex->sdl_texture = sdl_tex;
    tex->width = width;
    tex->height = height;
    tex->streaming = 1;
    tex->scale_mode = -1;
    texture_register(tex);
    return tex;
}

int window_texture_update(window_texture_t *tex, const void *pixels, int pitch) {
    if (tex == NULL || tex->sdl_texture == NULL || pixels == NULL) return 0;
    return SDL_UpdateTexture(tex->sdl_texture, NULL, pixels, pitch) == 0;
}

void window_raw_keys_enable(int enabled) {
    g_raw_keys_on = enabled != 0;
    g_raw_key_head = g_raw_key_tail = 0;
}

int window_raw_key_next(int *scancode, int *down) {
    if (g_raw_key_tail == g_raw_key_head) return 0;
    *scancode = g_raw_key_codes[g_raw_key_tail];
    *down = g_raw_key_down[g_raw_key_tail];
    g_raw_key_tail = (g_raw_key_tail + 1) % 64;
    return 1;
}

void window_destroy_texture(window_texture_t *tex) {
    if (tex == NULL) return;
    texture_unregister(tex);
    if (tex->sdl_texture != NULL) {
        SDL_DestroyTexture(tex->sdl_texture);
    }
    free(tex->backup);
    free(tex);
}

#define WINDOW_FADE_MS 420

static int window_is_floating(void) {
    SDL_DisplayMode mode;
    int ww = 0, wh = 0;
    if (g_window == NULL || SDL_GetCurrentDisplayMode(0, &mode) != 0) return 0;
    SDL_GetWindowSize(g_window, &ww, &wh);
    return ww != mode.w || wh != mode.h;
}

static void draw_resize_fade(void) {
    if (g_fade_start == 0) return;
    if (window_is_floating()) { g_fade_start = 0; return; }
    unsigned elapsed = SDL_GetTicks() - g_fade_start;
    if (elapsed >= WINDOW_FADE_MS) { g_fade_start = 0; return; }
    int alpha = 255 - (int)(255u * elapsed / WINDOW_FADE_MS);
    SDL_Rect none;
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(g_renderer, &w, &h);
    none.x = 0; none.y = 0; none.w = w; none.h = h;
    SDL_RenderSetViewport(g_renderer, NULL);
    SDL_RenderSetClipRect(g_renderer, NULL);
    SDL_RenderSetScale(g_renderer, 1.0f, 1.0f);
    SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(g_renderer, 17, 22, 29, (Uint8)alpha);
    SDL_RenderFillRect(g_renderer, &none);
    SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_NONE);
    SDL_RenderSetScale(g_renderer, g_scale, g_scale);
}

static void compose_frame(void) {
    if (g_frame_tex == NULL) return;
    SDL_SetRenderTarget(g_renderer, NULL);
    SDL_RenderSetViewport(g_renderer, NULL);
    SDL_RenderSetClipRect(g_renderer, NULL);
    SDL_RenderSetScale(g_renderer, 1.0f, 1.0f);
    int animating = 0;
    if (g_flip_start != 0 && g_old_tex != NULL) {
        unsigned elapsed = SDL_GetTicks() - g_flip_start;
        if (elapsed >= WINDOW_FLIP_MS) g_flip_start = 0;
        else animating = 1;
    }
    if (!animating) {
        SDL_SetTextureBlendMode(g_frame_tex, SDL_BLENDMODE_NONE);
        SDL_SetTextureAlphaMod(g_frame_tex, 255);
        SDL_RenderCopy(g_renderer, g_frame_tex, NULL, NULL);
    } else {
        float t = (float)(SDL_GetTicks() - g_flip_start) / (float)WINDOW_FLIP_MS;
        float ease = t * t * (3.0f - 2.0f * t);
        float angle = 180.0f * (1.0f - ease);
        float rad = angle * 3.14159265f / 180.0f;
        float c = rad < 0 ? -cosf(rad) : cosf(rad);
        float sn = sinf(rad);
        if (c < 0) c = -c;
        if (sn < 0) sn = -sn;
        float w = (float)g_frame_w, h = (float)g_frame_h;
        float fit_a = w / (w * c + h * sn);
        float fit_b = h / (w * sn + h * c);
        float fit = fit_a < fit_b ? fit_a : fit_b;
        if (fit > 1.0f) fit = 1.0f;
        SDL_Rect dst;
        dst.w = (int)(w * fit);
        dst.h = (int)(h * fit);
        dst.x = (g_frame_w - dst.w) / 2;
        dst.y = (g_frame_h - dst.h) / 2;
        float mix = t < 0.15f ? 0.0f : (t > 0.85f ? 1.0f : (t - 0.15f) / 0.70f);
        SDL_SetRenderDrawColor(g_renderer, 17, 22, 29, 255);
        SDL_RenderClear(g_renderer);
        SDL_SetTextureBlendMode(g_old_tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaMod(g_old_tex, 255);
        SDL_RenderCopyEx(g_renderer, g_old_tex, NULL, &dst, (double)angle, NULL, SDL_FLIP_NONE);
        SDL_SetTextureBlendMode(g_frame_tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaMod(g_frame_tex, (Uint8)(255.0f * mix));
        SDL_RenderCopyEx(g_renderer, g_frame_tex, NULL, &dst, (double)angle, NULL, SDL_FLIP_NONE);
    }
    SDL_RenderSetScale(g_renderer, g_scale, g_scale);
}

void window_present(void) {
    static int skipping;
    if (g_background && window_is_visible() && SDL_GetTicks() - g_background_since > 700u) {
        log_event("background flag cleared: window is visible but no foreground event arrived");
        g_background = 0;
        g_hold_until = 0;
        release_frame_textures();
        g_refresh_frames = 30;
    }
    if (g_background != skipping) {
        skipping = g_background;
        log_event(skipping ? "drawing paused" : "drawing resumed");
    }
    if (g_background || g_renderer == NULL) return;
    apply_cursor();
    if (g_hold_until != 0) {
        if (SDL_GetTicks() < g_hold_until) return;
        g_hold_until = 0;
    }
    compose_frame();
    draw_resize_fade();
    if (g_probe_until != 0) {
        unsigned now = SDL_GetTicks();
        if ((int)(now - g_probe_until) >= 0) {
            g_probe_until = 0;
        } else if (now - g_probe_last >= 500u) {
            Uint32 px = 0;
            SDL_Rect r = { g_width / 2, g_height / 2, 1, 1 };
            g_probe_last = now;
            if (SDL_RenderReadPixels(g_renderer, &r, SDL_PIXELFORMAT_RGBA32, &px, 4) == 0)
                log_event("probe: center pixel %08x", (unsigned)px);
            else
                log_event("probe: read failed: %s", SDL_GetError());
        }
    }
    SDL_RenderPresent(g_renderer);
    if (g_refresh_frames > 0) g_refresh_frames--;
    if (!g_vsync_active) {
        Uint32 spent = SDL_GetTicks() - g_last_frame_ticks;
        if (spent < 16) SDL_Delay(16 - spent);
    }
}

int window_get_width(void)  { return g_width; }
int window_get_height(void) { return g_height; }

int window_mouse_x(void) { return g_mouse_x; }
int window_mouse_y(void) { return g_mouse_y; }
int window_mouse_left_just_pressed(void) { return g_mouse_left_just_pressed; }
int window_mouse_left_down(void) { return g_mouse_left_down; }

int window_mouse_right_just_pressed(void) { return g_mouse_right_just_pressed; }
int window_mouse_right_down(void) { return g_mouse_right_down; }
int window_mouse_middle_just_pressed(void) { return g_mouse_middle_just_pressed; }
int window_mouse_middle_down(void) { return g_mouse_middle_down; }

int window_mouse_wheel_delta(void) { return g_mouse_wheel_delta; }
int window_pointer_is_touch(void) { return g_pointer_touch; }
unsigned int window_ticks(void) { return SDL_GetTicks(); }

int window_touch_count(void) {
    int count = 0;
    for (int i = 0; i < 2; i++) {
        if (g_fingers[i].active) count++;
    }
    return count;
}

int window_touch_point(int index, int *x, int *y) {
    int seen = 0;
    for (int i = 0; i < 2; i++) {
        if (!g_fingers[i].active) continue;
        if (seen++ != index) continue;
        if (x != NULL) *x = g_fingers[i].x;
        if (y != NULL) *y = g_fingers[i].y;
        return 1;
    }
    return 0;
}

int window_mouse_delta_x(void) { return g_mouse_delta_x; }
int window_mouse_delta_y(void) { return g_mouse_delta_y; }

void window_set_relative_mouse_mode(int enabled) {
    SDL_SetRelativeMouseMode(enabled ? SDL_TRUE : SDL_FALSE);
}

float window_get_delta_time(void) { return g_delta_time; }

void window_start_text_input(void) {
    if (g_text_input_suppressed) return;
    g_text_input_request = 1;
}
void window_stop_text_input(void) {
}

const char *window_text_input_this_frame(void) { return g_text_input_buffer; }

int window_key_just_pressed_backspace(void) { return g_key_backspace; }
int window_key_just_pressed_delete(void)    { return g_key_delete; }
int window_key_just_pressed_left(void)      { return g_key_left; }
int window_key_just_pressed_right(void)     { return g_key_right; }
int window_key_just_pressed_home(void)      { return g_key_home; }
int window_key_just_pressed_end(void)       { return g_key_end; }
int window_key_just_pressed_copy(void)      { return g_key_copy; }
int window_key_just_pressed_paste(void)     { return g_key_paste; }
int window_key_just_pressed_cut(void)       { return g_key_cut; }
int window_key_just_pressed_enter(void)     { return g_key_enter; }
int window_key_just_pressed_up(void)         { return g_key_up; }
int window_key_just_pressed_down(void)       { return g_key_down; }
int window_key_just_pressed_tab(void)        { return g_key_tab; }
int window_key_just_pressed_comment(void)    { return g_key_comment; }
int window_shift_held(void)                  { return (SDL_GetModState() & KMOD_SHIFT) != 0 || (g_virtual_mods & WINDOW_MOD_SHIFT) != 0; }
int window_ctrl_held(void)                   { return (SDL_GetModState() & KMOD_CTRL) != 0 || (g_virtual_mods & WINDOW_MOD_CTRL) != 0; }
int window_alt_held(void)                    { return (SDL_GetModState() & KMOD_ALT) != 0 || (g_virtual_mods & WINDOW_MOD_ALT) != 0; }
void window_set_virtual_mods(int mods)       { g_virtual_mods = mods & (WINDOW_MOD_CTRL | WINDOW_MOD_SHIFT | WINDOW_MOD_ALT); }
int window_get_virtual_mods(void)            { return g_virtual_mods; }
int window_key_event(int key)                { return key > 0 && key < (int)sizeof(g_key_events) ? g_key_events[key] : 0; }
int window_key_just_pressed_save(void)       { return g_key_save; }
int window_key_just_pressed_save_all(void)   { return g_key_save_all; }
int window_key_just_pressed_undo(void)       { return g_key_undo; }
int window_key_just_pressed_redo(void)       { return g_key_redo; }
int window_key_just_pressed_select_all(void) { return g_key_select_all; }

int window_key_down_w(void) { return SDL_GetKeyboardState(NULL)[SDL_SCANCODE_W]; }
int window_key_down_a(void) { return SDL_GetKeyboardState(NULL)[SDL_SCANCODE_A]; }
int window_key_down_s(void) { return SDL_GetKeyboardState(NULL)[SDL_SCANCODE_S]; }
int window_key_down_d(void) { return SDL_GetKeyboardState(NULL)[SDL_SCANCODE_D]; }
int window_key_down_q(void) { return SDL_GetKeyboardState(NULL)[SDL_SCANCODE_Q]; }
int window_key_down_e(void) { return SDL_GetKeyboardState(NULL)[SDL_SCANCODE_E]; }

int window_key_down_shift(void) {
    const Uint8 *keys = SDL_GetKeyboardState(NULL);
    return keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT];
}

int window_key_just_pressed_f(void) { return g_key_f; }
int window_key_just_pressed_escape(void) { return g_key_escape; }

char *window_get_clipboard_text(void) {
    if (!SDL_HasClipboardText()) {
        return NULL;
    }
    char *sdl_text = SDL_GetClipboardText();
    if (sdl_text == NULL) {
        return NULL;
    }
    char *copy = strdup(sdl_text);
    SDL_free(sdl_text);
    return copy;
}

void window_set_clipboard_text(const char *text) {
    SDL_SetClipboardText(text);
}

void window_set_clip_rect(int x, int y, int w, int h) {
    SDL_Rect rect = { x, y, w, h };
    SDL_RenderSetClipRect(g_renderer, &rect);
}

void window_clear_clip_rect(void) {
    SDL_RenderSetClipRect(g_renderer, NULL);
}

int window_controller_button(int button) {
    if (g_controller == NULL || button < 0 || button >= SDL_CONTROLLER_BUTTON_MAX) return 0;
    return SDL_GameControllerGetButton(g_controller, (SDL_GameControllerButton)button) != 0;
}

float window_controller_axis(int axis) {
    if (g_controller == NULL || axis < 0 || axis >= SDL_CONTROLLER_AXIS_MAX) return 0.0f;
    return (float)SDL_GameControllerGetAxis(g_controller, (SDL_GameControllerAxis)axis) / 32767.0f;
}

static void rebuild_graphics(void) {
    int raw_w = 0, raw_h = 0;
    if (g_window == NULL) return;
    log_event("rebuilding graphics");
    release_frame_textures();
    for (window_texture_t *t = g_textures; t != NULL; t = t->next) {
        if (t->sdl_texture != NULL) SDL_DestroyTexture(t->sdl_texture);
        t->sdl_texture = NULL;
    }
    for (window_render_target_t *r = g_targets; r != NULL; r = r->next) {
        if (r->texture != NULL) SDL_DestroyTexture(r->texture);
        r->texture = NULL;
    }
    if (g_renderer != NULL) SDL_DestroyRenderer(g_renderer);
    g_renderer = create_renderer(g_window);
    if (g_renderer == NULL) {
        log_event("rebuild failed: %s", SDL_GetError());
        g_rebuild_pending = 1;
        return;
    }
    {
        SDL_RendererInfo info;
        if (SDL_GetRendererInfo(g_renderer, &info) == 0) log_event("renderer: %s", info.name);
    }
    SDL_GetWindowSize(g_window, &raw_w, &raw_h);
    if (raw_w > 0 && raw_h > 0) apply_window_size(raw_w, raw_h);
    for (window_texture_t *t = g_textures; t != NULL; t = t->next) {
        t->sdl_texture = SDL_CreateTexture(g_renderer, t->streaming ? SDL_PIXELFORMAT_RGB888 : SDL_PIXELFORMAT_RGBA32,
                                           t->streaming ? SDL_TEXTUREACCESS_STREAMING : SDL_TEXTUREACCESS_STATIC,
                                           t->width, t->height);
        if (t->sdl_texture == NULL) continue;
        if (!t->streaming) {
            SDL_SetTextureBlendMode(t->sdl_texture, SDL_BLENDMODE_BLEND);
            if (t->backup != NULL) SDL_UpdateTexture(t->sdl_texture, NULL, t->backup, t->width * 4);
        }
        if (t->scale_mode >= 0) SDL_SetTextureScaleMode(t->sdl_texture, (SDL_ScaleMode)t->scale_mode);
    }
    for (window_render_target_t *r = g_targets; r != NULL; r = r->next) {
        r->texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, r->width, r->height);
        if (r->texture == NULL) continue;
        SDL_SetTextureBlendMode(r->texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(r->texture, r->nearest ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
    }
}

void window_shutdown(void) {
    if (g_controller != NULL) {
        SDL_GameControllerClose(g_controller);
        g_controller = NULL;
    }
    if (g_renderer != NULL) {
        release_frame_textures();
        SDL_DestroyRenderer(g_renderer);
        g_renderer = NULL;
    }
    if (g_window != NULL) {
        SDL_DestroyWindow(g_window);
        g_window = NULL;
    }
    SDL_Quit();
}
