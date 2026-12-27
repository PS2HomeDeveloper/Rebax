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

#ifndef WINDOW_H
#define WINDOW_H

int window_init(const char *title, int width, int height);
int window_should_close(void);
int window_close_requested(void);
void window_confirm_close(void);
void window_poll_events(void);
void window_clear(unsigned char r, unsigned char g, unsigned char b);
void window_fill_rect(int x, int y, int w, int h,
                       unsigned char r, unsigned char g, unsigned char b);
void window_fill_rect_alpha(int x, int y, int w, int h,
                            unsigned char r, unsigned char g, unsigned char b, unsigned char a);
void window_draw_triangles(const float *xy, const unsigned char *rgba, int vertex_count,
                           const int *indices, int index_count);
void window_set_cursor(int kind);

typedef struct window_texture window_texture_t;
typedef struct window_render_target window_render_target_t;

void window_texture_set_linear(window_texture_t *tex);
void window_texture_set_nearest(window_texture_t *tex);
void window_texture_set_modulate(window_texture_t *tex, unsigned char r, unsigned char g, unsigned char b);
void window_texture_set_alpha(window_texture_t *tex, unsigned char a);
void window_draw_triangles_textured(window_texture_t *tex, const float *xy, const float *uv, const unsigned char *rgba, int vertex_count);
float window_get_render_scale(void);
window_texture_t *window_create_texture(const unsigned char *rgba_pixels,
                                         int width, int height);
window_texture_t *window_create_text_texture(const unsigned char *rgba_pixels,
                                              int width, int height);
window_texture_t *window_create_label_texture(const unsigned char *rgba_pixels,
                                               int width, int height,
                                               unsigned char fill_r, unsigned char fill_g,
                                               unsigned char fill_b);
void window_set_text_color(unsigned char r, unsigned char g, unsigned char b);
void window_draw_texture(window_texture_t *tex, int x, int y, int w, int h);
void window_draw_texture_tinted(window_texture_t *tex, int x, int y, int w, int h,
                                 unsigned char r, unsigned char g, unsigned char b);
void window_draw_texture_tinted_alpha(window_texture_t *tex, int x, int y, int w, int h,
                                      unsigned char r, unsigned char g, unsigned char b, unsigned char a);
void window_draw_texture_region(window_texture_t *tex,
                                 int src_x, int src_y, int src_w, int src_h,
                                 int dst_x, int dst_y, int dst_w, int dst_h);
void window_draw_texture_region_tinted(window_texture_t *tex,
                                        int src_x, int src_y, int src_w, int src_h,
                                        int dst_x, int dst_y, int dst_w, int dst_h,
                                        unsigned char r, unsigned char g, unsigned char b);
void window_draw_texture_region_rotated(window_texture_t *tex,
                                         int src_x, int src_y, int src_w, int src_h,
                                         int dst_x, int dst_y, int dst_w, int dst_h,
                                         double angle_degrees);
void window_draw_texture_region_flipped(window_texture_t *tex,
                                         int src_x, int src_y, int src_w, int src_h,
                                         int dst_x, int dst_y, int dst_w, int dst_h,
                                         double angle_degrees, int flip_x, int flip_y);
window_texture_t *window_create_streaming_texture(int width, int height);
int window_texture_update(window_texture_t *tex, const void *pixels, int pitch);
void window_destroy_texture(window_texture_t *tex);

void window_raw_keys_enable(int enabled);
int window_raw_key_next(int *scancode, int *down);

window_render_target_t *window_create_render_target(int width, int height,
                                                     int nearest_filter);
void window_destroy_render_target(window_render_target_t *target);
int window_begin_render_target(window_render_target_t *target);
void window_end_render_target(void);
void window_draw_render_target(window_render_target_t *target,
                               int x, int y, int width, int height,
                               int nearest_filter);
void window_set_clip_rect(int x, int y, int w, int h);
void window_clear_clip_rect(void);

void window_present(void);
void window_set_ui_scale_percent(int percent);
int window_get_scale_percent(void);
int window_get_normal_size(int *width, int *height);
int window_get_width(void);
int window_get_height(void);

int window_mouse_x(void);
int window_mouse_y(void);
int window_mouse_left_just_pressed(void);
int window_mouse_left_down(void);
int window_mouse_right_just_pressed(void);
int window_mouse_right_down(void);
int window_mouse_middle_just_pressed(void);
int window_mouse_middle_down(void);
int window_mouse_wheel_delta(void);
int window_pointer_is_touch(void);
unsigned int window_ticks(void);
int window_touch_count(void);
int window_touch_point(int index, int *x, int *y);
int window_mouse_delta_x(void);
int window_mouse_delta_y(void);
void window_set_relative_mouse_mode(int enabled);
float window_get_delta_time(void);

void window_start_text_input(void);
void window_stop_text_input(void);
const char *window_text_input_this_frame(void);
int window_key_just_pressed_backspace(void);
int window_key_just_pressed_delete(void);
int window_key_just_pressed_left(void);
int window_key_just_pressed_right(void);
int window_key_just_pressed_home(void);
int window_key_just_pressed_end(void);
int window_key_just_pressed_copy(void);
int window_key_just_pressed_paste(void);
int window_key_just_pressed_cut(void);
int window_key_just_pressed_enter(void);
int window_key_just_pressed_up(void);
int window_key_just_pressed_down(void);
int window_key_just_pressed_tab(void);
int window_key_just_pressed_comment(void);
int window_shift_held(void);
int window_ctrl_held(void);
int window_alt_held(void);
void window_set_virtual_mods(int mods);
int window_get_virtual_mods(void);

enum {
    WINDOW_KEY_PAGE_UP = 1, WINDOW_KEY_PAGE_DOWN, WINDOW_KEY_HOME, WINDOW_KEY_END,
    WINDOW_KEY_UP, WINDOW_KEY_DOWN, WINDOW_KEY_LEFT, WINDOW_KEY_RIGHT,
    WINDOW_KEY_ENTER, WINDOW_KEY_ESCAPE, WINDOW_KEY_TAB, WINDOW_KEY_SPACE,
    WINDOW_KEY_F3, WINDOW_KEY_EQUALS, WINDOW_KEY_MINUS, WINDOW_KEY_ZERO,
    WINDOW_KEY_BACKSPACE, WINDOW_KEY_DELETE,
    WINDOW_KEY_A = 32
};
#define WINDOW_KEY_LETTER(c) (WINDOW_KEY_A + ((c) - 'a'))
#define WINDOW_MOD_CTRL  2
#define WINDOW_MOD_SHIFT 4
#define WINDOW_MOD_ALT   8
int window_key_event(int key);
int window_key_just_pressed_save(void);
int window_key_just_pressed_save_all(void);
int window_key_just_pressed_undo(void);
int window_key_just_pressed_redo(void);
int window_key_just_pressed_select_all(void);

int window_key_down_w(void);
int window_key_down_a(void);
int window_key_down_s(void);
int window_key_down_d(void);
int window_key_down_q(void);
int window_key_down_e(void);
int window_key_down_shift(void);
int window_key_just_pressed_f(void);
int window_key_just_pressed_escape(void);
int window_controller_button(int button);
float window_controller_axis(int axis);

char *window_get_clipboard_text(void);
void window_set_clipboard_text(const char *text);
void window_shutdown(void);

#endif
