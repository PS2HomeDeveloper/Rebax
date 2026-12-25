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
#include "editor/ui/vector_draw.h"
#include "render/shape_draw.h"

#define BG_R  0x1A
#define BG_G  0x1A
#define BG_B  0x1D

#define CAM_FOV_DEG   60.0f
#define CAM_NEAR       0.15f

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

static const int k_axis_color[3][3] = { { 232, 72, 72 }, { 110, 200, 70 }, { 70, 140, 240 } };

#define GRID_LEVELS 4
#define GRID_BASE_R 196
#define GRID_BASE_G 196
#define GRID_BASE_B 210
#define GIZMO_PIXELS 96.0f
#define GIZMO_HIT_MOUSE 9.0f
#define GIZMO_HIT_TOUCH 20.0f
#define GIZMO_MIN_AXIS_PIXELS 14.0f

static float vp3d_focal_px(int view_h) {
    return ((float)view_h * 0.5f) / tanf(CAM_FOV_DEG * (VP3D_PI / 180.0f) * 0.5f);
}

static float vp3d_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static float vp3d_fade(float distance, float fade_start, float fade_end) {
    if (distance <= fade_start) return 1.0f;
    if (distance >= fade_end) return 0.0f;
    float t = (fade_end - distance) / (fade_end - fade_start);
    return t * t * (3.0f - 2.0f * t);
}

static int vp3d_clip_segment(float x0, float y0, float x1, float y1, float left, float top, float right, float bottom, float *out_t0, float *out_t1) {
    float t0 = 0.0f, t1 = 1.0f;
    float dx = x1 - x0, dy = y1 - y0;
    float p[4] = { -dx, dx, -dy, dy };
    float q[4] = { x0 - left, right - x0, y0 - top, bottom - y0 };
    for (int i = 0; i < 4; i++) {
        if (p[i] == 0.0f) {
            if (q[i] < 0.0f) return 0;
        } else {
            float t = q[i] / p[i];
            if (p[i] < 0.0f) { if (t > t1) return 0; if (t > t0) t0 = t; }
            else { if (t < t0) return 0; if (t < t1) t1 = t; }
        }
    }
    *out_t0 = t0;
    *out_t1 = t1;
    return 1;
}

static void vp3d_draw_fading_line(const vp3d_camera_basis_t *cam, vp3d_vec3_t world_a, vp3d_vec3_t world_b,
                                  int x, int y, int w, int h, float fade_start, float fade_end,
                                  float alpha, float thickness, int r, int g, int b, int segments) {
    enum { MAX_SEGMENTS = 32 };
    float sx[MAX_SEGMENTS + 1], sy[MAX_SEGMENTS + 1], al[MAX_SEGMENTS + 1];
    vp3d_vec3_t va = vp3d_world_to_view(world_a, cam);
    vp3d_vec3_t vb = vp3d_world_to_view(world_b, cam);
    if (segments > MAX_SEGMENTS) segments = MAX_SEGMENTS;
    if (segments < 1) segments = 1;
    if (!vp3d_clip_near(&va, &vb)) return;
    for (int i = 0; i <= segments; i++) {
        float t = (float)i / (float)segments;
        vp3d_vec3_t p = { va.x + (vb.x - va.x) * t, va.y + (vb.y - va.y) * t, va.z + (vb.z - va.z) * t };
        float distance = sqrtf(p.x * p.x + p.y * p.y + p.z * p.z);
        al[i] = alpha * vp3d_fade(distance, fade_start, fade_end);
        vp3d_view_to_screen(p, x, y, w, h, &sx[i], &sy[i]);
    }
    for (int i = 0; i < segments; i++) {
        float t0, t1;
        if (al[i] < 0.01f && al[i + 1] < 0.01f) continue;
        if (!vp3d_clip_segment(sx[i], sy[i], sx[i + 1], sy[i + 1], (float)x, (float)y, (float)(x + w), (float)(y + h), &t0, &t1)) continue;
        float ax = sx[i] + (sx[i + 1] - sx[i]) * t0, ay = sy[i] + (sy[i + 1] - sy[i]) * t0;
        float bx = sx[i] + (sx[i + 1] - sx[i]) * t1, by = sy[i] + (sy[i + 1] - sy[i]) * t1;
        vd_line_fade(ax, ay, al[i] + (al[i + 1] - al[i]) * t0, bx, by, al[i] + (al[i + 1] - al[i]) * t1, thickness, r, g, b);
    }
}

static void vp3d_draw_grid(const vp3d_camera_basis_t *cam, int x, int y, int w, int h) {
    float height = fabsf(cam->eye.y);
    if (height < 0.01f) height = 0.01f;
    int base = (int)floorf(log10f(height)) - 2;
    for (int level = 0; level < GRID_LEVELS; level++) {
        float step = powf(10.0f, (float)(base + level));
        float ratio = height / step;
        float strength = vp3d_clampf((50.0f - ratio) / 36.0f, 0.0f, 1.0f) * vp3d_clampf((ratio - 0.25f) / 0.75f, 0.0f, 1.0f);
        if (strength < 0.02f) continue;
        float fade_end = 60.0f * step;
        if (fade_end < height * 1.2f) fade_end = height * 1.2f;
        float fade_start = fade_end * 0.35f;
        float reach = fade_end;
        int first_x = (int)floorf((cam->eye.x - reach) / step), last_x = (int)ceilf((cam->eye.x + reach) / step);
        int first_z = (int)floorf((cam->eye.z - reach) / step), last_z = (int)ceilf((cam->eye.z + reach) / step);
        for (int k = first_x; k <= last_x; k++) {
            float kf = (float)k * step;
            float alpha = 0.20f * strength * (k % 10 == 0 ? 1.8f : 1.0f);
            if (k == 0) continue;
            vp3d_vec3_t a = { kf, 0.0f, cam->eye.z - reach };
            vp3d_vec3_t b = { kf, 0.0f, cam->eye.z + reach };
            vp3d_draw_fading_line(cam, a, b, x, y, w, h, fade_start, fade_end, alpha, 1.0f, GRID_BASE_R, GRID_BASE_G, GRID_BASE_B, 12);
        }
        for (int k = first_z; k <= last_z; k++) {
            float kf = (float)k * step;
            float alpha = 0.20f * strength * (k % 10 == 0 ? 1.8f : 1.0f);
            if (k == 0) continue;
            vp3d_vec3_t a = { cam->eye.x - reach, 0.0f, kf };
            vp3d_vec3_t b = { cam->eye.x + reach, 0.0f, kf };
            vp3d_draw_fading_line(cam, a, b, x, y, w, h, fade_start, fade_end, alpha, 1.0f, GRID_BASE_R, GRID_BASE_G, GRID_BASE_B, 12);
        }
    }
}

static void vp3d_draw_axes(const vp3d_camera_basis_t *cam, int x, int y, int w, int h) {
    float height = fabsf(cam->eye.y);
    float extent = height * 40.0f;
    if (extent < 300.0f) extent = 300.0f;
    float start = extent * 0.25f;
    vp3d_vec3_t xa = { -extent, 0.0f, 0.0f }, xb = { extent, 0.0f, 0.0f };
    vp3d_vec3_t ya = { 0.0f, -extent, 0.0f }, yb = { 0.0f, extent, 0.0f };
    vp3d_vec3_t za = { 0.0f, 0.0f, -extent }, zb = { 0.0f, 0.0f, extent };
    vp3d_draw_fading_line(cam, xa, xb, x, y, w, h, start, extent, 0.95f, 2.0f, k_axis_color[0][0], k_axis_color[0][1], k_axis_color[0][2], 24);
    vp3d_draw_fading_line(cam, za, zb, x, y, w, h, start, extent, 0.95f, 2.0f, k_axis_color[2][0], k_axis_color[2][1], k_axis_color[2][2], 24);
    vp3d_draw_fading_line(cam, ya, yb, x, y, w, h, start, extent, 0.95f, 2.0f, k_axis_color[1][0], k_axis_color[1][1], k_axis_color[1][2], 24);
}

static void draw_orientation_gizmo(const vp3d_camera_basis_t *cam, int x, int y, int w) {
    const float length = 26.0f;
    float cx = (float)(x + w - 48), cy = (float)(y + 48);
    vp3d_vec3_t dirs[3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    float depth[3], sx[3], sy[3];
    int order[3] = { 0, 1, 2 };
    if (w < 140) return;
    for (int i = 0; i < 3; i++) {
        sx[i] = cx + vp3d_dot(dirs[i], cam->xaxis) * length;
        sy[i] = cy - vp3d_dot(dirs[i], cam->yaxis) * length;
        depth[i] = vp3d_dot(dirs[i], cam->zaxis);
    }
    for (int i = 0; i < 2; i++)
        for (int j = i + 1; j < 3; j++)
            if (depth[order[j]] < depth[order[i]]) { int t = order[i]; order[i] = order[j]; order[j] = t; }
    vd_begin();
    vd_circle(cx, cy, length + 12.0f, 20, 20, 24, 0.45f);
    for (int n = 0; n < 3; n++) {
        int i = order[n];
        float alpha = depth[i] >= 0.0f ? 1.0f : 0.55f;
        vd_line(cx, cy, sx[i], sy[i], 2.0f, k_axis_color[i][0], k_axis_color[i][1], k_axis_color[i][2], alpha);
        vd_circle(sx[i], sy[i], depth[i] >= 0.0f ? 4.0f : 3.0f, k_axis_color[i][0], k_axis_color[i][1], k_axis_color[i][2], alpha);
    }
    vd_end();
}

typedef struct {
    int valid;
    float origin[3];
    float ox, oy;
    float tip_x[3], tip_y[3];
    float world_length;
} vp3d_gizmo_t;

static int g_gizmo_node = -1;
static int g_gizmo_drag = -1;
static int g_gizmo_hover = -1;
static int g_gizmo_pointer_was_down = 0;
static float g_gizmo_grab_param = 0.0f;
static float g_gizmo_start[3];

static int vp3d_gizmo_compute(vp3d_gizmo_t *g, const vp3d_camera_basis_t *cam, int x, int y, int w, int h) {
    int selected = scene_data_get_selected_index();
    float t[9];
    g->valid = 0;
    if (selected < 0 || !scene_data_has_transform_3d(selected)) return 0;
    scene_data_world_transform_3d(selected, t);
    g->origin[0] = t[0]; g->origin[1] = t[1]; g->origin[2] = t[2];
    vp3d_vec3_t origin = { t[0], t[1], t[2] };
    vp3d_vec3_t v = vp3d_world_to_view(origin, cam);
    if (v.z > -CAM_NEAR * 2.0f) return 0;
    float depth = -v.z;
    g->world_length = GIZMO_PIXELS * depth / vp3d_focal_px(h);
    vp3d_view_to_screen(v, x, y, w, h, &g->ox, &g->oy);
    for (int axis = 0; axis < 3; axis++) {
        vp3d_vec3_t tip = origin;
        if (axis == 0) tip.x += g->world_length;
        if (axis == 1) tip.y += g->world_length;
        if (axis == 2) tip.z += g->world_length;
        vp3d_vec3_t tv = vp3d_world_to_view(tip, cam);
        if (tv.z > -CAM_NEAR) tv.z = -CAM_NEAR;
        vp3d_view_to_screen(tv, x, y, w, h, &g->tip_x[axis], &g->tip_y[axis]);
    }
    g->valid = 1;
    return 1;
}

static float vp3d_segment_distance(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay;
    float len2 = dx * dx + dy * dy;
    float t = len2 > 0.0001f ? ((px - ax) * dx + (py - ay) * dy) / len2 : 0.0f;
    t = vp3d_clampf(t, 0.0f, 1.0f);
    float cx = ax + dx * t - px, cy = ay + dy * t - py;
    return sqrtf(cx * cx + cy * cy);
}

static float vp3d_axis_screen_length(const vp3d_gizmo_t *g, int axis) {
    float dx = g->tip_x[axis] - g->ox, dy = g->tip_y[axis] - g->oy;
    return sqrtf(dx * dx + dy * dy);
}

static int vp3d_pointer_read(int x, int y, int w, int h, int *px, int *py, int *down, int *is_touch) {
    int count = window_touch_count();
    *is_touch = 0;
    if (count == 1) {
        window_touch_point(0, px, py);
        *down = 1;
        *is_touch = 1;
    } else if (count == 0) {
        *px = window_mouse_x();
        *py = window_mouse_y();
        *down = window_mouse_left_down();
    } else {
        *px = *py = 0;
        *down = 0;
    }
    return point_in_view(*px, *py, x, y, w, h);
}

static int vp3d_axis_param(const vp3d_camera_basis_t *cam, int x, int y, int w, int h, int px, int py,
                           const float origin[3], int axis, float *out_param) {
    float focal = vp3d_focal_px(h);
    float cx = (float)x + (float)w * 0.5f, cy = (float)y + (float)h * 0.5f;
    float dvx = ((float)px - cx) / focal, dvy = -((float)py - cy) / focal, dvz = -1.0f;
    vp3d_vec3_t d = {
        cam->xaxis.x * dvx + cam->yaxis.x * dvy + cam->zaxis.x * dvz,
        cam->xaxis.y * dvx + cam->yaxis.y * dvy + cam->zaxis.y * dvz,
        cam->xaxis.z * dvx + cam->yaxis.z * dvy + cam->zaxis.z * dvz
    };
    vp3d_vec3_t dir = { axis == 0 ? 1.0f : 0.0f, axis == 1 ? 1.0f : 0.0f, axis == 2 ? 1.0f : 0.0f };
    vp3d_vec3_t w0 = { cam->eye.x - origin[0], cam->eye.y - origin[1], cam->eye.z - origin[2] };
    float a = vp3d_dot(d, d), b = vp3d_dot(d, dir), dd = vp3d_dot(d, w0), e = vp3d_dot(dir, w0);
    float denom = a - b * b;
    if (denom < 0.00001f * a) return 0;
    *out_param = (a * e - b * dd) / denom;
    return 1;
}

static int vp3d_gizmo_update(int x, int y, int w, int h) {
    vp3d_camera_basis_t cam = vp3d_build_camera_basis();
    vp3d_gizmo_t g;
    int px, py, down, is_touch;
    int inside = vp3d_pointer_read(x, y, w, h, &px, &py, &down, &is_touch);
    int pressed = down && !g_gizmo_pointer_was_down;
    int selected = scene_data_get_selected_index();
    g_gizmo_pointer_was_down = down;

    if (g_gizmo_drag >= 0) {
        float param;
        if (!down || selected != g_gizmo_node || !scene_data_has_transform_3d(selected)) {
            g_gizmo_drag = -1;
            return 0;
        }
        if (vp3d_axis_param(&cam, x, y, w, h, px, py, g_gizmo_start, g_gizmo_drag, &param)) {
            float delta = param - g_gizmo_grab_param;
            float p[3] = { g_gizmo_start[0], g_gizmo_start[1], g_gizmo_start[2] };
            p[g_gizmo_drag] += delta;
            scene_data_set_world_position_3d(selected, p[0], p[1], p[2]);
        }
        return 1;
    }

    g_gizmo_hover = -1;
    if (g_fly_active || !vp3d_gizmo_compute(&g, &cam, x, y, w, h)) return 0;
    if (inside) {
        float best = is_touch || pressed ? GIZMO_HIT_TOUCH : GIZMO_HIT_MOUSE;
        float limit = is_touch ? GIZMO_HIT_TOUCH : GIZMO_HIT_MOUSE;
        int hit = -1;
        for (int axis = 0; axis < 3; axis++) {
            if (vp3d_axis_screen_length(&g, axis) < GIZMO_MIN_AXIS_PIXELS) continue;
            float dist = vp3d_segment_distance((float)px, (float)py, g.ox, g.oy, g.tip_x[axis], g.tip_y[axis]);
            if (dist <= limit && dist < best + 0.001f) { best = dist; hit = axis; }
        }
        if (!is_touch) g_gizmo_hover = hit;
        if (pressed && hit >= 0) {
            float param;
            g_gizmo_start[0] = g.origin[0]; g_gizmo_start[1] = g.origin[1]; g_gizmo_start[2] = g.origin[2];
            if (vp3d_axis_param(&cam, x, y, w, h, px, py, g_gizmo_start, hit, &param)) {
                g_gizmo_drag = hit;
                g_gizmo_node = selected;
                g_gizmo_grab_param = param;
                return 1;
            }
        }
    }
    return 0;
}

static void vp3d_gizmo_draw(const vp3d_camera_basis_t *cam, int x, int y, int w, int h) {
    vp3d_gizmo_t g;
    int order[3] = { 0, 1, 2 };
    float depth[3];
    if (!vp3d_gizmo_compute(&g, cam, x, y, w, h)) return;
    {
        vp3d_vec3_t dirs[3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
        for (int axis = 0; axis < 3; axis++) depth[axis] = vp3d_dot(dirs[axis], cam->zaxis);
    }
    for (int i = 0; i < 2; i++)
        for (int j = i + 1; j < 3; j++)
            if (depth[order[j]] < depth[order[i]]) { int t = order[i]; order[i] = order[j]; order[j] = t; }
    vd_begin();
    vd_circle(g.ox, g.oy, 4.5f, 245, 245, 245, 0.95f);
    for (int n = 0; n < 3; n++) {
        int axis = order[n];
        int active = g_gizmo_drag == axis, hover = g_gizmo_hover == axis;
        int r = k_axis_color[axis][0], gg = k_axis_color[axis][1], b = k_axis_color[axis][2];
        float length = vp3d_axis_screen_length(&g, axis);
        float alpha = length < GIZMO_MIN_AXIS_PIXELS ? 0.35f : 1.0f;
        if (active || hover) {
            r = r + (255 - r) / 3;
            gg = gg + (255 - gg) / 3;
            b = b + (255 - b) / 3;
        }
        vd_arrow(g.ox, g.oy, g.tip_x[axis], g.tip_y[axis], active ? 4.0f : 3.0f, 16.0f, 13.0f, r, gg, b, alpha);
    }
    vd_end();
}

typedef struct {
    int index;
    float depth;
} vp3d_draw_item_t;

static vp3d_draw_item_t *g_items = NULL;
static int g_items_capacity = 0;

static int vp3d_compare_items(const void *a, const void *b) {
    float da = ((const vp3d_draw_item_t *)a)->depth, db = ((const vp3d_draw_item_t *)b)->depth;
    return da < db ? -1 : (da > db ? 1 : 0);
}

static void vp3d_draw_nodes(const vp3d_camera_basis_t *cam, int x, int y, int w, int h) {
    int selected = scene_data_get_selected_index();
    int node_count = scene_data_get_node_count();
    int count = 0;
    if (node_count > g_items_capacity) {
        free(g_items);
        g_items = (vp3d_draw_item_t *)malloc(sizeof(vp3d_draw_item_t) * (size_t)node_count);
        g_items_capacity = g_items != NULL ? node_count : 0;
    }
    if (g_items == NULL) return;
    for (int i = 0; i < node_count; i++) {
        const node_editor_registry_entry_t *ed = node_editor_registry_get(scene_data_get_type(i));
        float depth = 0.0f;
        if (ed == NULL || ed->draw_3d == NULL) continue;
        if (scene_data_has_transform_3d(i)) {
            float t[9];
            scene_data_world_transform_3d(i, t);
            depth = vp3d_world_to_view((vp3d_vec3_t){ t[0], t[1], t[2] }, cam).z;
        }
        g_items[count].index = i;
        g_items[count].depth = depth;
        count++;
    }
    qsort(g_items, (size_t)count, sizeof(vp3d_draw_item_t), vp3d_compare_items);
    for (int n = 0; n < count; n++) {
        int i = g_items[n].index;
        node_type_t type = scene_data_get_type(i);
        const node_editor_registry_entry_t *ed = node_editor_registry_get(type);
        const node_registry_entry_t *schema = node_registry_get(type);
        node_property_value_t *values = scene_data_get_values(i);
        if (schema == NULL || values == NULL) continue;
        if (scene_data_has_transform_3d(i) && scene_data_get_parent(i) >= 0) {
            node_property_value_t world[32];
            float t[9];
            int count_values = schema->property_count < 32 ? schema->property_count : 32;
            for (int p = 0; p < count_values; p++) world[p] = values[p];
            scene_data_world_transform_3d(i, t);
            for (int p = 0; p < 9; p++) world[p].f = t[p];
            ed->draw_3d(world, count_values, x, y, w, h, (i == selected));
            continue;
        }
        ed->draw_3d(values, schema->property_count, x, y, w, h, (i == selected));
    }
}

void development_3d_update(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return;
    ensure_camera_initialized();
    if (vp3d_gizmo_update(x, y, w, h)) {
        g_touch.previous_count = window_touch_count();
        g_touch.valid = 0;
        g_touch.tap_candidate = 0;
        return;
    }
    vp3d_camera_update(x, y, w, h);
}

void development_3d_draw(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return;

    window_set_clip_rect(x, y, w, h);
    window_fill_rect(x, y, w, h, BG_R, BG_G, BG_B);

    vp3d_camera_basis_t cam = vp3d_build_camera_basis();

    vd_begin();
    vp3d_draw_grid(&cam, x, y, w, h);
    vp3d_draw_axes(&cam, x, y, w, h);
    vd_end();

    vp3d_draw_nodes(&cam, x, y, w, h);
    vp3d_gizmo_draw(&cam, x, y, w, h);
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

void development_3d_get_camera(shape_draw_camera_t *camera, int cam_x, int cam_y, int cam_w, int cam_h) {
    vp3d_camera_basis_t cam = vp3d_build_camera_basis();
    camera->eye[0] = cam.eye.x; camera->eye[1] = cam.eye.y; camera->eye[2] = cam.eye.z;
    camera->right[0] = cam.xaxis.x; camera->right[1] = cam.xaxis.y; camera->right[2] = cam.xaxis.z;
    camera->up[0] = cam.yaxis.x; camera->up[1] = cam.yaxis.y; camera->up[2] = cam.yaxis.z;
    camera->back[0] = cam.zaxis.x; camera->back[1] = cam.zaxis.y; camera->back[2] = cam.zaxis.z;
    camera->focal = vp3d_focal_px(cam_h);
    camera->center_x = (float)cam_x + (float)cam_w * 0.5f;
    camera->center_y = (float)cam_y + (float)cam_h * 0.5f;
    camera->near_plane = CAM_NEAR;
}
