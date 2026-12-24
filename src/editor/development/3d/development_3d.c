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
#include <stddef.h>
#include <stdlib.h>

#include "editor/development/3d/development_3d.h"
#include "platform/common/window.h"
#include "scene/scene_data.h"
#include "nodes/editor/node_editor_registry.h"

#define BG_R  0x1A
#define BG_G  0x1A
#define BG_B  0x1D

#define GRID_R  0x3F
#define GRID_G  0x3F
#define GRID_B  0x42

#define AXIS_X_R  220
#define AXIS_X_G   60
#define AXIS_X_B   60

#define AXIS_Y_R  120
#define AXIS_Y_G  200
#define AXIS_Y_B   60

#define AXIS_Z_R   60
#define AXIS_Z_G  130
#define AXIS_Z_B  235

#define GRID_MAJOR_R  0x58
#define GRID_MAJOR_G  0x58
#define GRID_MAJOR_B  0x5E

#define GRID_RADIUS_LINES  40
#define GRID_MAJOR_EVERY   10

#define CAM_FOV_DEG   60.0f
#define CAM_NEAR       0.15f

#define GRID_LINE_THICKNESS  1
#define AXIS_LINE_THICKNESS  2

#define VP3D_PI  3.14159265358979323846f
#define PITCH_LIMIT  (89.0f * VP3D_PI / 180.0f)

static float g_cam_pos_x    = 9.0f;
static float g_cam_pos_y    = 7.0f;
static float g_cam_pos_z    = 9.0f;
static float g_cam_yaw      = 0.0f;
static float g_cam_pitch    = 0.0f;
static int   g_cam_ready    = 0;
static float g_orbit_dist   = 14.5f;

static int   g_fly_active   = 0;
static float g_fly_speed    = 4.0f;

#define FLY_SPEED_MIN       0.5f
#define FLY_SPEED_MAX      40.0f
#define FLY_SPEED_WHEEL_MULT 1.15f
#define MOUSE_LOOK_SENSITIVITY 0.0028f
#define TOUCH_LOOK_SENSITIVITY 0.0050f
#define WHEEL_ZOOM_FRACTION 0.12f
#define ORBIT_DIST_MIN 0.2f
#define ORBIT_DIST_MAX 5000.0f
#define FOCUS_DIST 8.0f
#define TAP_MAX_MS 280u
#define DOUBLE_TAP_MS 380u
#define TAP_MOVE_PX 14
#define SHIFT_BOOST_MULTIPLIER 3.0f

typedef struct { float x, y, z; } vp3d_vec3_t;

static vp3d_vec3_t vp3d_sub(vp3d_vec3_t a, vp3d_vec3_t b) {
    vp3d_vec3_t r = { a.x - b.x, a.y - b.y, a.z - b.z };
    return r;
}

static vp3d_vec3_t vp3d_cross(vp3d_vec3_t a, vp3d_vec3_t b) {
    vp3d_vec3_t r = {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
    return r;
}

static float vp3d_dot(vp3d_vec3_t a, vp3d_vec3_t b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static vp3d_vec3_t vp3d_normalize(vp3d_vec3_t a) {
    float len = sqrtf(vp3d_dot(a, a));
    if (len < 0.00001f) {
        vp3d_vec3_t zero = { 0.0f, 0.0f, 0.0f };
        return zero;
    }
    vp3d_vec3_t r = { a.x / len, a.y / len, a.z / len };
    return r;
}

static vp3d_vec3_t vp3d_forward_from_angles(float yaw, float pitch) {
    vp3d_vec3_t f = {
        cosf(pitch) * sinf(yaw),
        sinf(pitch),
        cosf(pitch) * cosf(yaw)
    };
    return f;
}

static void ensure_camera_initialized(void) {
    if (g_cam_ready) return;
    g_cam_ready = 1;

    vp3d_vec3_t eye    = { g_cam_pos_x, g_cam_pos_y, g_cam_pos_z };
    vp3d_vec3_t target = { 0.0f, 0.0f, 0.0f };
    vp3d_vec3_t fwd = vp3d_normalize(vp3d_sub(target, eye));

    g_cam_pitch = asinf(fwd.y);
    g_cam_yaw   = atan2f(fwd.x, fwd.z);
}

typedef struct {
    vp3d_vec3_t eye;
    vp3d_vec3_t xaxis, yaxis, zaxis;
} vp3d_camera_basis_t;

static vp3d_camera_basis_t vp3d_build_camera_basis(void) {
    ensure_camera_initialized();

    vp3d_camera_basis_t cam;
    vp3d_vec3_t eye = { g_cam_pos_x, g_cam_pos_y, g_cam_pos_z };
    vp3d_vec3_t forward = vp3d_forward_from_angles(g_cam_yaw, g_cam_pitch);
    vp3d_vec3_t world_up = { 0.0f, 1.0f, 0.0f };

    cam.eye = eye;
    cam.zaxis = vp3d_normalize((vp3d_vec3_t){ -forward.x, -forward.y, -forward.z });
    cam.xaxis = vp3d_normalize(vp3d_cross(world_up, cam.zaxis));
    cam.yaxis = vp3d_cross(cam.zaxis, cam.xaxis);
    return cam;
}

static void move_eye(vp3d_vec3_t dir, float amount) {
    g_cam_pos_x += dir.x * amount;
    g_cam_pos_y += dir.y * amount;
    g_cam_pos_z += dir.z * amount;
}

static float clamp_dist(float value) {
    if (value < ORBIT_DIST_MIN) return ORBIT_DIST_MIN;
    if (value > ORBIT_DIST_MAX) return ORBIT_DIST_MAX;
    return value;
}

static void look_by(float yaw_delta, float pitch_delta) {
    g_cam_yaw += yaw_delta;
    g_cam_pitch += pitch_delta;
    if (g_cam_pitch >  PITCH_LIMIT) g_cam_pitch =  PITCH_LIMIT;
    if (g_cam_pitch < -PITCH_LIMIT) g_cam_pitch = -PITCH_LIMIT;
}

static void camera_axes(vp3d_vec3_t *forward, vp3d_vec3_t *right, vp3d_vec3_t *up) {
    vp3d_vec3_t world_up = { 0.0f, 1.0f, 0.0f };
    *forward = vp3d_forward_from_angles(g_cam_yaw, g_cam_pitch);
    *right = vp3d_normalize(vp3d_cross(*forward, world_up));
    *up = vp3d_cross(*right, *forward);
}

static float pixel_to_world(int view_h) {
    float fov_rad = CAM_FOV_DEG * (VP3D_PI / 180.0f);
    return g_orbit_dist * 2.0f * tanf(fov_rad * 0.5f) / (float)(view_h > 1 ? view_h : 1);
}

static void orbit_by(float yaw_delta, float pitch_delta) {
    vp3d_vec3_t forward, right, up;
    camera_axes(&forward, &right, &up);
    vp3d_vec3_t pivot = { g_cam_pos_x + forward.x * g_orbit_dist, g_cam_pos_y + forward.y * g_orbit_dist, g_cam_pos_z + forward.z * g_orbit_dist };
    look_by(yaw_delta, pitch_delta);
    forward = vp3d_forward_from_angles(g_cam_yaw, g_cam_pitch);
    g_cam_pos_x = pivot.x - forward.x * g_orbit_dist;
    g_cam_pos_y = pivot.y - forward.y * g_orbit_dist;
    g_cam_pos_z = pivot.z - forward.z * g_orbit_dist;
}

static void pan_by(float screen_dx, float screen_dy, int view_h) {
    vp3d_vec3_t forward, right, up;
    float k = pixel_to_world(view_h);
    camera_axes(&forward, &right, &up);
    move_eye(right, -screen_dx * k);
    move_eye(up, screen_dy * k);
}

static void zoom_by(float amount) {
    vp3d_vec3_t forward, right, up;
    float limit = g_orbit_dist - ORBIT_DIST_MIN;
    camera_axes(&forward, &right, &up);
    if (amount > limit) amount = limit;
    move_eye(forward, amount);
    g_orbit_dist = clamp_dist(g_orbit_dist - amount);
}

static void focus_selected(void) {
    vp3d_vec3_t forward, right, up;
    float target[3] = { 0.0f, 0.0f, 0.0f };
    int selected = scene_data_get_selected_index();
    if (selected >= 0 && scene_data_has_transform_3d(selected)) {
        float t[9];
        scene_data_world_transform_3d(selected, t);
        target[0] = t[0]; target[1] = t[1]; target[2] = t[2];
    }
    camera_axes(&forward, &right, &up);
    g_orbit_dist = FOCUS_DIST;
    g_cam_pos_x = target[0] - forward.x * g_orbit_dist;
    g_cam_pos_y = target[1] - forward.y * g_orbit_dist;
    g_cam_pos_z = target[2] - forward.z * g_orbit_dist;
}

static int point_in_view(int px, int py, int x, int y, int w, int h) {
    return px >= x && px < x + w && py >= y && py < y + h;
}

typedef struct {
    int previous_count;
    int valid;
    int last_x, last_y;
    float last_cx, last_cy, last_dist;
    int tap_candidate;
    int tap_x, tap_y;
    unsigned tap_down_tick;
    unsigned last_tap_tick;
} touch_state_t;

static touch_state_t g_touch;

static void update_touch(int x, int y, int w, int h) {
    int count = window_touch_count();
    unsigned now = window_ticks();
    if (count == 0) {
        if (g_touch.previous_count == 1 && g_touch.tap_candidate && now - g_touch.tap_down_tick <= TAP_MAX_MS) {
            if (g_touch.last_tap_tick != 0 && now - g_touch.last_tap_tick <= DOUBLE_TAP_MS) {
                focus_selected();
                g_touch.last_tap_tick = 0;
            } else {
                g_touch.last_tap_tick = now;
            }
        }
        g_touch.valid = 0;
        g_touch.tap_candidate = 0;
    } else if (count == 1) {
        int tx = 0, ty = 0;
        window_touch_point(0, &tx, &ty);
        if (g_touch.previous_count != 1) {
            g_touch.valid = point_in_view(tx, ty, x, y, w, h);
            g_touch.tap_candidate = g_touch.valid;
            g_touch.tap_x = tx; g_touch.tap_y = ty;
            g_touch.tap_down_tick = now;
        } else if (g_touch.valid) {
            look_by(-(float)(tx - g_touch.last_x) * TOUCH_LOOK_SENSITIVITY, -(float)(ty - g_touch.last_y) * TOUCH_LOOK_SENSITIVITY);
            if (abs(tx - g_touch.tap_x) > TAP_MOVE_PX || abs(ty - g_touch.tap_y) > TAP_MOVE_PX) g_touch.tap_candidate = 0;
        }
        g_touch.last_x = tx; g_touch.last_y = ty;
    } else {
        int ax = 0, ay = 0, bx = 0, by = 0;
        window_touch_point(0, &ax, &ay);
        window_touch_point(1, &bx, &by);
        float cx = (float)(ax + bx) * 0.5f, cy = (float)(ay + by) * 0.5f;
        float ddx = (float)(ax - bx), ddy = (float)(ay - by);
        float dist = sqrtf(ddx * ddx + ddy * ddy);
        if (g_touch.previous_count < 2) {
            g_touch.valid = point_in_view((int)cx, (int)cy, x, y, w, h);
        } else if (g_touch.valid) {
            zoom_by((dist - g_touch.last_dist) * g_orbit_dist / (float)(h > 1 ? h : 1));
            pan_by(cx - g_touch.last_cx, cy - g_touch.last_cy, h);
        }
        g_touch.tap_candidate = 0;
        g_touch.last_cx = cx; g_touch.last_cy = cy; g_touch.last_dist = dist;
    }
    g_touch.previous_count = count;
}

static int g_mouse_drag = 0;

static void vp3d_camera_update(int x, int y, int w, int h) {
    ensure_camera_initialized();

    int mx = window_mouse_x();
    int my = window_mouse_y();
    int inside = point_in_view(mx, my, x, y, w, h);
    float dt = window_get_delta_time();

    update_touch(x, y, w, h);

    if (!g_fly_active) {
        if (inside && window_mouse_right_just_pressed() && window_touch_count() == 0) {
            g_fly_active = 1;
            window_set_relative_mouse_mode(1);
        }
    } else if (!window_mouse_right_down()) {
        g_fly_active = 0;
        window_set_relative_mouse_mode(0);
    }

    if (g_fly_active) {
        float dx = (float)window_mouse_delta_x();
        float dy = (float)window_mouse_delta_y();
        look_by(-dx * MOUSE_LOOK_SENSITIVITY, -dy * MOUSE_LOOK_SENSITIVITY);

        int wheel = window_mouse_wheel_delta();
        if (wheel > 0) {
            g_fly_speed *= FLY_SPEED_WHEEL_MULT;
        } else if (wheel < 0) {
            g_fly_speed /= FLY_SPEED_WHEEL_MULT;
        }
        if (g_fly_speed < FLY_SPEED_MIN) g_fly_speed = FLY_SPEED_MIN;
        if (g_fly_speed > FLY_SPEED_MAX) g_fly_speed = FLY_SPEED_MAX;

        vp3d_vec3_t forward, right, up;
        camera_axes(&forward, &right, &up);
        float speed = g_fly_speed * dt * (window_key_down_shift() ? SHIFT_BOOST_MULTIPLIER : 1.0f);

        if (window_key_down_w()) move_eye(forward, speed);
        if (window_key_down_s()) move_eye(forward, -speed);
        if (window_key_down_d()) move_eye(right, speed);
        if (window_key_down_a()) move_eye(right, -speed);
        if (window_key_down_e()) g_cam_pos_y += speed;
        if (window_key_down_q()) g_cam_pos_y -= speed;
    } else {
        int wheel = window_mouse_wheel_delta();
        if (inside && wheel != 0) {
            int steps = wheel > 0 ? wheel : -wheel;
            if (steps > 5) steps = 5;
            for (int i = 0; i < steps; i++) zoom_by(g_orbit_dist * WHEEL_ZOOM_FRACTION * (wheel > 0 ? 1.0f : -1.0f));
        }
        if (!g_mouse_drag && inside && window_mouse_middle_just_pressed()) g_mouse_drag = 1;
        else if (g_mouse_drag && !window_mouse_middle_down()) g_mouse_drag = 0;
        if (g_mouse_drag) {
            float dx = (float)window_mouse_delta_x();
            float dy = (float)window_mouse_delta_y();
            if (window_key_down_shift()) pan_by(dx, dy, h);
            else orbit_by(-dx * MOUSE_LOOK_SENSITIVITY, -dy * MOUSE_LOOK_SENSITIVITY);
        }
    }

    if (inside && window_key_just_pressed_f()) focus_selected();
}

void development_3d_update(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return;
    vp3d_camera_update(x, y, w, h);
}

static vp3d_vec3_t vp3d_world_to_view(vp3d_vec3_t world_point, const vp3d_camera_basis_t *cam) {
    vp3d_vec3_t d = vp3d_sub(world_point, cam->eye);
    vp3d_vec3_t v = {
        vp3d_dot(d, cam->xaxis),
        vp3d_dot(d, cam->yaxis),
        vp3d_dot(d, cam->zaxis)
    };
    return v;
}

static void vp3d_view_to_screen(vp3d_vec3_t v, int cam_x, int cam_y, int cam_w, int cam_h,
                                 float *out_sx, float *out_sy) {
    float aspect   = (float)cam_w / (float)cam_h;
    float fov_rad  = CAM_FOV_DEG * (VP3D_PI / 180.0f);
    float focal    = 1.0f / tanf(fov_rad * 0.5f);
    float persp    = focal / (-v.z);

    float ndc_x = (v.x * persp) / aspect;
    float ndc_y = (v.y * persp);

    *out_sx = (float)cam_x + (float)cam_w * 0.5f + ndc_x * (float)cam_w * 0.5f;
    *out_sy = (float)cam_y + (float)cam_h * 0.5f - ndc_y * (float)cam_h * 0.5f;
}

static int vp3d_clip_near(vp3d_vec3_t *a, vp3d_vec3_t *b) {
    int a_behind = (a->z > -CAM_NEAR);
    int b_behind = (b->z > -CAM_NEAR);

    if (a_behind && b_behind) return 0;
    if (!a_behind && !b_behind) return 1;

    float t = (-CAM_NEAR - a->z) / (b->z - a->z);
    vp3d_vec3_t clipped = {
        a->x + (b->x - a->x) * t,
        a->y + (b->y - a->y) * t,
        -CAM_NEAR
    };
    if (a_behind) *a = clipped; else *b = clipped;
    return 1;
}

#define LINE_TEX_SIZE  4

typedef struct {
    window_texture_t *tex;
    int ready;
} vp3d_line_tex_t;

static vp3d_line_tex_t g_tex_grid = {0};
static vp3d_line_tex_t g_tex_grid_major = {0};
static vp3d_line_tex_t g_tex_axis_x = {0};
static vp3d_line_tex_t g_tex_axis_y = {0};
static vp3d_line_tex_t g_tex_axis_z = {0};

static void vp3d_ensure_line_tex(vp3d_line_tex_t *slot, unsigned char r, unsigned char g, unsigned char b) {
    if (slot->ready) return;
    slot->ready = 1;

    unsigned char pixels[LINE_TEX_SIZE * LINE_TEX_SIZE * 4];
    for (int i = 0; i < LINE_TEX_SIZE * LINE_TEX_SIZE; i++) {
        pixels[i * 4 + 0] = r;
        pixels[i * 4 + 1] = g;
        pixels[i * 4 + 2] = b;
        pixels[i * 4 + 3] = 0xFF;
    }
    slot->tex = window_create_texture(pixels, LINE_TEX_SIZE, LINE_TEX_SIZE);
}

static void vp3d_draw_screen_line(vp3d_line_tex_t *slot, float x0, float y0, float x1, float y1,
                                   int thickness) {
    if (slot->tex == NULL) return;

    float dx = x1 - x0;
    float dy = y1 - y0;
    float length = sqrtf(dx * dx + dy * dy);
    if (length < 0.5f) return;

    float angle_deg = atan2f(dy, dx) * (180.0f / VP3D_PI);

    float cx = (x0 + x1) * 0.5f;
    float cy = (y0 + y1) * 0.5f;

    int dst_w = (int)(length + 0.5f);
    int dst_h = thickness;
    if (dst_w < 1) dst_w = 1;
    int dst_x = (int)(cx - (float)dst_w * 0.5f);
    int dst_y = (int)(cy - (float)dst_h * 0.5f);

    window_draw_texture_region_rotated(slot->tex, 0, 0, LINE_TEX_SIZE, LINE_TEX_SIZE,
                                        dst_x, dst_y, dst_w, dst_h, (double)angle_deg);
}

static int clip_to_view(float *x0, float *y0, float *x1, float *y1, float left, float top, float right, float bottom) {
    float t0 = 0.0f, t1 = 1.0f;
    float dx = *x1 - *x0, dy = *y1 - *y0;
    float p[4] = { -dx, dx, -dy, dy };
    float q[4] = { *x0 - left, right - *x0, *y0 - top, bottom - *y0 };
    for (int i = 0; i < 4; i++) {
        if (p[i] == 0.0f) {
            if (q[i] < 0.0f) return 0;
        } else {
            float t = q[i] / p[i];
            if (p[i] < 0.0f) { if (t > t1) return 0; if (t > t0) t0 = t; }
            else { if (t < t0) return 0; if (t < t1) t1 = t; }
        }
    }
    {
        float nx0 = *x0 + t0 * dx, ny0 = *y0 + t0 * dy;
        float nx1 = *x0 + t1 * dx, ny1 = *y0 + t1 * dy;
        *x0 = nx0; *y0 = ny0; *x1 = nx1; *y1 = ny1;
    }
    return 1;
}

static void vp3d_draw_world_line(const vp3d_camera_basis_t *cam,
                                  vp3d_vec3_t world_a, vp3d_vec3_t world_b,
                                  int cam_x, int cam_y, int cam_w, int cam_h,
                                  vp3d_line_tex_t *slot, int thickness) {
    vp3d_vec3_t va = vp3d_world_to_view(world_a, cam);
    vp3d_vec3_t vb = vp3d_world_to_view(world_b, cam);

    if (!vp3d_clip_near(&va, &vb)) return;

    float sx0, sy0, sx1, sy1;
    vp3d_view_to_screen(va, cam_x, cam_y, cam_w, cam_h, &sx0, &sy0);
    vp3d_view_to_screen(vb, cam_x, cam_y, cam_w, cam_h, &sx1, &sy1);

    if (!clip_to_view(&sx0, &sy0, &sx1, &sy1, (float)cam_x, (float)cam_y, (float)(cam_x + cam_w), (float)(cam_y + cam_h))) return;
    vp3d_draw_screen_line(slot, sx0, sy0, sx1, sy1, thickness);
}

static float ground_row(const vp3d_camera_basis_t *cam, float distance, int x, int y, int w, int h) {
    vp3d_vec3_t forward = vp3d_forward_from_angles(g_cam_yaw, g_cam_pitch);
    vp3d_vec3_t flat = vp3d_normalize((vp3d_vec3_t){ forward.x, 0.0f, forward.z });
    vp3d_vec3_t point = { cam->eye.x + flat.x * distance, 0.0f, cam->eye.z + flat.z * distance };
    vp3d_vec3_t v = vp3d_world_to_view(point, cam);
    float sx, sy;
    if (v.z > -CAM_NEAR) v.z = -CAM_NEAR;
    vp3d_view_to_screen(v, x, y, w, h, &sx, &sy);
    return sy;
}

static void draw_distance_fade(const vp3d_camera_basis_t *cam, int x, int y, int w, int h, float radius) {
    vp3d_vec3_t forward = vp3d_forward_from_angles(g_cam_yaw, g_cam_pitch);
    vp3d_vec3_t flat = vp3d_normalize((vp3d_vec3_t){ forward.x, 0.0f, forward.z });
    vp3d_vec3_t horizon_v = { vp3d_dot(flat, cam->xaxis), vp3d_dot(flat, cam->yaxis), vp3d_dot(flat, cam->zaxis) };
    float horizon_sy = (float)y + (float)h * 0.5f;
    float far_sy = ground_row(cam, radius * 0.8f, x, y, w, h);
    float near_sy = ground_row(cam, radius * 0.3f, x, y, w, h);
    if (horizon_v.z < -0.0001f) {
        float focal = 1.0f / tanf(CAM_FOV_DEG * (VP3D_PI / 180.0f) * 0.5f);
        horizon_sy = (float)y + (float)h * 0.5f - (horizon_v.y * focal / (-horizon_v.z)) * (float)h * 0.5f;
    }
    float solid_top = horizon_sy < far_sy ? horizon_sy : far_sy;
    float solid_bottom = horizon_sy < far_sy ? far_sy : horizon_sy;
    float ramp_from = far_sy, ramp_to = near_sy;
    int bands = 24;
    if (solid_bottom > solid_top)
        window_fill_rect(x, (int)solid_top, w, (int)(solid_bottom - solid_top) + 1, BG_R, BG_G, BG_B);
    for (int i = 0; i < bands; i++) {
        float t0 = (float)i / (float)bands, t1 = (float)(i + 1) / (float)bands;
        float y0 = ramp_from + (ramp_to - ramp_from) * t0, y1 = ramp_from + (ramp_to - ramp_from) * t1;
        float top = y0 < y1 ? y0 : y1, bottom = y0 < y1 ? y1 : y0;
        int alpha = (int)(255.0f * (1.0f - (t0 + t1) * 0.5f));
        if (bottom - top < 0.5f) continue;
        window_fill_rect_alpha(x, (int)top, w, (int)(bottom - top) + 1, BG_R, BG_G, BG_B, (unsigned char)alpha);
    }
}

static void draw_orientation_gizmo(const vp3d_camera_basis_t *cam, int x, int y, int w) {
    const float length = 26.0f;
    int cx = x + w - 48, cy = y + 48;
    vp3d_vec3_t dirs[3] = { {1, 0, 0}, {0, 1, 0}, {0, 0, 1} };
    vp3d_line_tex_t *textures[3] = { &g_tex_axis_x, &g_tex_axis_y, &g_tex_axis_z };
    float depth[3], sx[3], sy[3];
    int order[3] = { 0, 1, 2 };
    if (w < 140) return;
    for (int i = 0; i < 3; i++) {
        vp3d_vec3_t v = vp3d_world_to_view(dirs[i], &(vp3d_camera_basis_t){ {0, 0, 0}, cam->xaxis, cam->yaxis, cam->zaxis });
        sx[i] = (float)cx + v.x * length;
        sy[i] = (float)cy - v.y * length;
        depth[i] = v.z;
    }
    for (int i = 0; i < 2; i++)
        for (int j = i + 1; j < 3; j++)
            if (depth[order[j]] < depth[order[i]]) { int t = order[i]; order[i] = order[j]; order[j] = t; }
    for (int n = 0; n < 3; n++) {
        int i = order[n];
        int tip = depth[i] >= 0.0f ? 6 : 4;
        vp3d_draw_screen_line(textures[i], (float)cx, (float)cy, sx[i], sy[i], 2);
        if (textures[i]->tex != NULL)
            window_draw_texture_region_rotated(textures[i]->tex, 0, 0, LINE_TEX_SIZE, LINE_TEX_SIZE, (int)sx[i] - tip / 2, (int)sy[i] - tip / 2, tip, tip, 0.0);
    }
}

void development_3d_draw(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return;

    vp3d_ensure_line_tex(&g_tex_grid, GRID_R, GRID_G, GRID_B);
    vp3d_ensure_line_tex(&g_tex_grid_major, GRID_MAJOR_R, GRID_MAJOR_G, GRID_MAJOR_B);
    vp3d_ensure_line_tex(&g_tex_axis_x, AXIS_X_R, AXIS_X_G, AXIS_X_B);
    vp3d_ensure_line_tex(&g_tex_axis_y, AXIS_Y_R, AXIS_Y_G, AXIS_Y_B);
    vp3d_ensure_line_tex(&g_tex_axis_z, AXIS_Z_R, AXIS_Z_G, AXIS_Z_B);

    window_set_clip_rect(x, y, w, h);
    window_fill_rect(x, y, w, h, BG_R, BG_G, BG_B);

    vp3d_camera_basis_t cam = vp3d_build_camera_basis();

    float height = fabsf(cam.eye.y);
    float step = 1.0f;
    while (height >= step * 8.0f && step < 100000.0f) step *= 10.0f;
    float radius = (float)GRID_RADIUS_LINES * step;
    float reach = radius * 1.5f;
    float major_step = step * (float)GRID_MAJOR_EVERY;

    {
        int first_x = (int)floorf((cam.eye.x - reach) / step), last_x = (int)ceilf((cam.eye.x + reach) / step);
        int first_z = (int)floorf((cam.eye.z - reach) / step), last_z = (int)ceilf((cam.eye.z + reach) / step);
        for (int pass = 0; pass < 2; pass++) {
            vp3d_line_tex_t *tex = pass == 0 ? &g_tex_grid : &g_tex_grid_major;
            for (int k = first_x; k <= last_x; k++) {
                float kf = (float)k * step;
                int major = fmodf(fabsf(kf), major_step) < step * 0.5f;
                if (k == 0 || (pass == 1) != major) continue;
                vp3d_vec3_t a = { kf, 0.0f, cam.eye.z - reach };
                vp3d_vec3_t b = { kf, 0.0f, cam.eye.z + reach };
                vp3d_draw_world_line(&cam, a, b, x, y, w, h, tex, GRID_LINE_THICKNESS);
            }
            for (int k = first_z; k <= last_z; k++) {
                float kf = (float)k * step;
                int major = fmodf(fabsf(kf), major_step) < step * 0.5f;
                if (k == 0 || (pass == 1) != major) continue;
                vp3d_vec3_t a = { cam.eye.x - reach, 0.0f, kf };
                vp3d_vec3_t b = { cam.eye.x + reach, 0.0f, kf };
                vp3d_draw_world_line(&cam, a, b, x, y, w, h, tex, GRID_LINE_THICKNESS);
            }
        }
    }

    {
        vp3d_vec3_t xa = { -reach, 0.0f, 0.0f };
        vp3d_vec3_t xb = {  reach, 0.0f, 0.0f };
        vp3d_draw_world_line(&cam, xa, xb, x, y, w, h, &g_tex_axis_x, AXIS_LINE_THICKNESS);

        vp3d_vec3_t za = { 0.0f, 0.0f, -reach };
        vp3d_vec3_t zb = { 0.0f, 0.0f,  reach };
        vp3d_draw_world_line(&cam, za, zb, x, y, w, h, &g_tex_axis_z, AXIS_LINE_THICKNESS);

        vp3d_vec3_t ya = { 0.0f, -radius * 0.5f, 0.0f };
        vp3d_vec3_t yb = { 0.0f,  radius * 0.5f, 0.0f };
        vp3d_draw_world_line(&cam, ya, yb, x, y, w, h, &g_tex_axis_y, AXIS_LINE_THICKNESS);
    }

    draw_distance_fade(&cam, x, y, w, h, radius);

    {
        int selected = scene_data_get_selected_index();
        int node_count = scene_data_get_node_count();
        for (int i = 0; i < node_count; i++) {
            node_type_t type = scene_data_get_type(i);
            const node_editor_registry_entry_t *ed = node_editor_registry_get(type);
            if (ed == NULL || ed->draw_3d == NULL) continue;

            const node_registry_entry_t *schema = node_registry_get(type);
            node_property_value_t *values = scene_data_get_values(i);
            if (schema == NULL || values == NULL) continue;

            if (scene_data_has_transform_3d(i) && scene_data_get_parent(i) >= 0) {
                node_property_value_t world[16];
                float t[9];
                int n = schema->property_count < 16 ? schema->property_count : 16;
                for (int p = 0; p < n; p++) world[p] = values[p];
                scene_data_world_transform_3d(i, t);
                for (int p = 0; p < 9; p++) world[p].f = t[p];
                ed->draw_3d(world, n, x, y, w, h, (i == selected));
                continue;
            }
            ed->draw_3d(values, schema->property_count, x, y, w, h, (i == selected));
        }
    }

    draw_orientation_gizmo(&cam, x, y, w);
    window_clear_clip_rect();
}

int development_3d_project(float world_x, float world_y, float world_z,
                         int cam_x, int cam_y, int cam_w, int cam_h,
                         int *out_screen_x, int *out_screen_y) {
    vp3d_camera_basis_t cam = vp3d_build_camera_basis();
    vp3d_vec3_t world_point = { world_x, world_y, world_z };
    vp3d_vec3_t v = vp3d_world_to_view(world_point, &cam);

    if (v.z > -CAM_NEAR) {
        return 0;
    }

    float sx, sy;
    vp3d_view_to_screen(v, cam_x, cam_y, cam_w, cam_h, &sx, &sy);
    *out_screen_x = (int)(sx + 0.5f);
    *out_screen_y = (int)(sy + 0.5f);
    return 1;
}
