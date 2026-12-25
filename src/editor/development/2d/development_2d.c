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

#include "editor/ui/theme.h"
#include <stdlib.h>
#include <math.h>
#include <float.h>
#include <string.h>

#include "editor/development/2d/development_2d.h"
#include "platform/common/window.h"
#include "scene/scene_data.h"
#include "nodes/editor/node_editor_registry.h"
#include "nodes/node_registry.h"
#include "node_types.h"
#include "editor/panels/properties.h"
#include "project/current_project.h"
#include "nodes/editor/sprite2d.h"
#include "editor/ui/vector_draw.h"

#define BG_R 0x2B
#define BG_G 0x2B
#define BG_B 0x2E
#define GRID_R 0x3F
#define GRID_G 0x3F
#define GRID_B 0x42
#define AXIS_X_R 220
#define AXIS_X_G 60
#define AXIS_X_B 60
#define AXIS_Y_R 60
#define AXIS_Y_G 200
#define AXIS_Y_B 90
#define GRID_SPACING 32
#define ZOOM_MIN 0.1f
#define ZOOM_MAX 8.0f
#define ZOOM_WHEEL_MULT 1.15f
#define GIZMO_LENGTH 54
#define VIEW_SCROLLBAR_SIZE 10
#define VIEW_EDGE_GAP 12
#define VIEW_SCROLLBAR_MIN_THUMB 24
#define INITIAL_WORLD_HALF_RANGE 1024.0f
#define WORLD_RANGE_MARGIN 10.0f

typedef enum { DRAG_NONE, DRAG_MOVE, DRAG_AXIS_X, DRAG_AXIS_Y, DRAG_MARQUEE } drag_mode_t;
typedef struct {
    int dragging;
    int start_mouse;
    int start_thumb;
    float start_camera;
} axis_scroll_state_t;

static float g_pan_offset_x, g_pan_offset_y, g_zoom = 1.0f;
static int g_pan_active;
static int g_touch_pan;
static int g_pinch_active;
static float g_pinch_dist, g_pinch_mx, g_pinch_my;
static int g_focus_scene_pending;
static drag_mode_t g_drag_mode;
static float g_last_world_x, g_last_world_y;
static int g_marquee_start_x, g_marquee_start_y, g_marquee_x, g_marquee_y;
static float g_world_min_x = -INITIAL_WORLD_HALF_RANGE;
static float g_world_max_x = INITIAL_WORLD_HALF_RANGE;
static float g_world_min_y = -INITIAL_WORLD_HALF_RANGE;
static float g_world_max_y = INITIAL_WORLD_HALF_RANGE;
static axis_scroll_state_t g_horizontal_scroll, g_vertical_scroll;

void development_2d_focus_scene(void) { g_focus_scene_pending = 1; }

static float camera_world_x(void) { return -g_pan_offset_x / g_zoom; }
static float camera_world_y(void) { return -g_pan_offset_y / g_zoom; }

static int is_visible_2d_node(int index, const node_registry_entry_t **out_schema,
                              node_property_value_t **out_values) {
    node_type_t type = scene_data_get_type(index);
    const node_editor_registry_entry_t *editor = node_editor_registry_get(type);
    const node_registry_entry_t *schema = node_registry_get(type);
    node_property_value_t *values = scene_data_get_values(index);
    if (editor == NULL || editor->draw_2d == NULL || schema == NULL || values == NULL ||
        schema->property_count < 2 || schema->properties[0].type != NODE_PROPERTY_TYPE_FLOAT ||
        schema->properties[1].type != NODE_PROPERTY_TYPE_FLOAT) return 0;
    if (out_schema) *out_schema = schema;
    if (out_values) *out_values = values;
    return 1;
}

#define WORLD_VALUES_MAX 32
static const node_property_value_t *world_values(int i, node_property_value_t *out, int count) {
    node_property_value_t *values = scene_data_get_values(i);
    if (values == NULL || count > WORLD_VALUES_MAX) return values;
    memcpy(out, values, (size_t)count * sizeof(*out));
    float x, y, r, sx, sy;
    scene_data_world_transform(i, &x, &y, &r, &sx, &sy);
    out[0].f = x; out[1].f = y; out[2].f = r; out[3].f = sx; out[4].f = sy;
    return out;
}

static void world_xy(int i, float *x, float *y) {
    float r, sx, sy;
    scene_data_world_transform(i, x, y, &r, &sx, &sy);
}

static void expand_world_range(int view_w, int view_h) {
    (void)view_w; (void)view_h;
    const float margin = WORLD_RANGE_MARGIN;
    float min_x = FLT_MAX, max_x = -FLT_MAX, min_y = FLT_MAX, max_y = -FLT_MAX;
    for (int i = 0; i < scene_data_get_node_count(); i++) {
        const node_registry_entry_t *schema;
        node_property_value_t *values;
        if (!is_visible_2d_node(i, &schema, &values)) continue;
        float half_w = 0.0f, half_h = 0.0f, wx, wy;
        world_xy(i, &wx, &wy);
        if (scene_data_get_type(i) == NODE_TYPE_SPRITE_2D && schema->property_count >= 9) {
            half_w = (values[6].i > 0 ? values[6].i : 32) * fabsf(values[3].f) * 0.5f;
            half_h = (values[7].i > 0 ? values[7].i : 32) * fabsf(values[4].f) * 0.5f;
        }
        if (wx - half_w < min_x) min_x = wx - half_w;
        if (wx + half_w > max_x) max_x = wx + half_w;
        if (wy - half_h < min_y) min_y = wy - half_h;
        if (wy + half_h > max_y) max_y = wy + half_h;
    }
    if (min_x == FLT_MAX) { min_x = max_x = min_y = max_y = 0.0f; }
    float cx = camera_world_x(), cy = camera_world_y();
    if (cx < min_x) min_x = cx;
    if (cx > max_x) max_x = cx;
    if (cy < min_y) min_y = cy;
    if (cy > max_y) max_y = cy;
    g_world_min_x = min_x - margin;
    g_world_max_x = max_x + margin;
    g_world_min_y = min_y - margin;
    g_world_max_y = max_y + margin;
}

static int ancestor_selected(int i) {
    int p = scene_data_get_parent(i), guard = 0;
    while (p >= 0 && guard++ < 128) {
        if (scene_data_is_selected(p)) return 1;
        p = scene_data_get_parent(p);
    }
    return 0;
}

static void move_selected(float dx, float dy) {
    for (int i = 0; i < scene_data_get_node_count(); i++) {
        if (!scene_data_is_selected(i) || !is_visible_2d_node(i, NULL, NULL) || ancestor_selected(i)) continue;
        float wx, wy;
        world_xy(i, &wx, &wy);
        scene_data_set_world_position(i, wx + dx, wy + dy);
    }
}

static void find_camera_2d(float *x, float *y, float *zoom) {
    int best = -1;
    for (int i = 0; i < scene_data_get_node_count(); i++) {
        node_property_value_t *values;
        if (scene_data_get_type(i) != NODE_TYPE_CAMERA_2D) continue;
        values = scene_data_get_values(i);
        if (values == NULL) continue;
        if (best < 0) best = i;
        if (values[6].i) { best = i; break; }
    }
    if (best < 0) return;
    {
        node_property_value_t *values = scene_data_get_values(best);
        float wx, wy;
        world_xy(best, &wx, &wy);
        *x = wx;
        *y = wy;
        *zoom = values[5].f > 0.01f ? values[5].f : 1.0f;
    }
}

static int point_near(int px, int py, int x, int y, int radius) {
    return abs(px - x) <= radius && abs(py - y) <= radius;
}

static float segment_distance(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay;
    float len2 = dx * dx + dy * dy;
    float t = len2 > 0.0001f ? ((px - ax) * dx + (py - ay) * dy) / len2 : 0.0f;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    float cx = ax + dx * t - px, cy = ay + dy * t - py;
    return sqrtf(cx * cx + cy * cy);
}

static int gizmo_hit_axis(int mx, int my, int sx, int sy) {
    float reach = window_pointer_is_touch() ? 18.0f : 9.0f;
    float dx = segment_distance((float)mx, (float)my, (float)sx, (float)sy, (float)(sx + GIZMO_LENGTH), (float)sy);
    float dy = segment_distance((float)mx, (float)my, (float)sx, (float)sy, (float)sx, (float)(sy - GIZMO_LENGTH));
    if (dx > reach && dy > reach) return 0;
    return dx <= dy ? 1 : 2;
}

static int hit_node(int mx, int my, int x, int y, int w, int h) {
    for (int i = scene_data_get_node_count() - 1; i >= 0; i--) {
        const node_registry_entry_t *schema;
        node_property_value_t *values;
        if (!is_visible_2d_node(i, &schema, &values)) continue;
        int sx, sy;
        node_property_value_t wv[WORLD_VALUES_MAX];
        const node_property_value_t *world = world_values(i, wv, schema->property_count);
        development_2d_project(world[0].f, world[1].f, x, y, w, h, &sx, &sy);
        if (scene_data_get_type(i) == NODE_TYPE_SPRITE_2D &&
            sprite2d_editor_hit_test(world, schema->property_count, mx, my, sx, sy, g_zoom)) return i;
        if (point_near(mx, my, sx, sy, 12)) return i;
    }
    return -1;
}

static void finish_marquee(int x, int y, int w, int h) {
    int left = g_marquee_start_x < g_marquee_x ? g_marquee_start_x : g_marquee_x;
    int right = g_marquee_start_x > g_marquee_x ? g_marquee_start_x : g_marquee_x;
    int top = g_marquee_start_y < g_marquee_y ? g_marquee_start_y : g_marquee_y;
    int bottom = g_marquee_start_y > g_marquee_y ? g_marquee_start_y : g_marquee_y;
    if (right - left < 4 && bottom - top < 4) return;
    scene_data_clear_selection();
    int last = -1;
    for (int i = 0; i < scene_data_get_node_count(); i++) {
        if (!is_visible_2d_node(i, NULL, NULL)) continue;
        float wx, wy;
        int sx, sy;
        world_xy(i, &wx, &wy);
        development_2d_project(wx, wy, x, y, w, h, &sx, &sy);
        if (sx >= left && sx <= right && sy >= top && sy <= bottom) {
            scene_data_add_to_selection(i);
            last = i;
        }
    }
    if (last >= 0) properties_panel_set_selected(last);
    else properties_panel_clear_selection();
}

static void axis_thumb(float camera, float range_min, float range_max, float zoom,
                       int track_start, int track_len, int view_px,
                       int *out_thumb_start, int *out_thumb_len) {
    float span = range_max - range_min;
    if (span < 1.0f) span = 1.0f;
    float content_px = span * zoom + (float)view_px;
    int thumb = (int)((float)track_len * (float)view_px / content_px);
    if (thumb < VIEW_SCROLLBAR_MIN_THUMB) thumb = VIEW_SCROLLBAR_MIN_THUMB;
    if (thumb > track_len) thumb = track_len;
    float max_scroll = span * zoom;
    float progress = max_scroll > 0.0f ? (camera - range_min) * zoom / max_scroll : 0.0f;
    if (progress < 0.0f) progress = 0.0f;
    if (progress > 1.0f) progress = 1.0f;
    int travel = track_len - thumb;
    *out_thumb_start = track_start + (int)(progress * (float)travel + 0.5f);
    *out_thumb_len = thumb;
}

static void update_axis_scroll(axis_scroll_state_t *state, int horizontal,
                               int track_start, int track_len, int track_cross_start,
                               int track_cross_len, int view_px,
                               float range_min, float range_max, float *camera) {
    int mouse = horizontal ? window_mouse_x() : window_mouse_y();
    int cross = horizontal ? window_mouse_y() : window_mouse_x();
    int in_track = mouse >= track_start && mouse < track_start + track_len &&
                   cross >= track_cross_start && cross < track_cross_start + track_cross_len;
    int thumb_start, thumb_len;
    axis_thumb(*camera, range_min, range_max, g_zoom, track_start, track_len, view_px,
               &thumb_start, &thumb_len);
    if (window_mouse_left_just_pressed() && in_track) {
        if (mouse >= thumb_start && mouse < thumb_start + thumb_len) {
            state->dragging = 1;
            state->start_mouse = mouse;
            state->start_thumb = thumb_start;
            state->start_camera = *camera;
        } else {
            int target_thumb = mouse - thumb_len / 2;
            int travel = track_len - thumb_len;
            float progress = travel > 0 ? (float)(target_thumb - track_start) / (float)travel : 0.5f;
            if (progress < 0.0f) progress = 0.0f;
            if (progress > 1.0f) progress = 1.0f;
            *camera = range_min + progress * (range_max - range_min);
            state->dragging = 1;
            state->start_mouse = mouse;
            state->start_thumb = target_thumb;
            state->start_camera = *camera;
        }
    }
    if (!window_mouse_left_down()) state->dragging = 0;
    if (state->dragging && window_mouse_left_down()) {
        int travel = track_len - thumb_len;
        float progress = travel > 0 ? (float)(state->start_thumb - track_start + mouse - state->start_mouse) /
                                     (float)travel : 0.5f;
        if (progress < 0.0f) progress = 0.0f;
        if (progress > 1.0f) progress = 1.0f;
        *camera = range_min + progress * (range_max - range_min);
    }
}

static void draw_axis_scrollbar(int horizontal, int track_start, int track_len,
                                int cross_start, int cross_len, int view_px,
                                float range_min, float range_max, float camera) {
    int thumb_start, thumb_len;
    axis_thumb(camera, range_min, range_max, g_zoom, track_start, track_len, view_px,
               &thumb_start, &thumb_len);
    unsigned char thumb_color = 115;
    int mx = window_mouse_x(), my = window_mouse_y();
    int hover = horizontal
        ? (mx >= thumb_start && mx < thumb_start + thumb_len && my >= cross_start && my < cross_start + cross_len)
        : (my >= thumb_start && my < thumb_start + thumb_len && mx >= cross_start && mx < cross_start + cross_len);
    if (hover) thumb_color = 155;
    if (horizontal) {
        window_fill_rect(track_start, cross_start, track_len, cross_len, UI_RGB(UI_COLOR_SURFACE_PANEL));
        window_fill_rect(thumb_start, cross_start + 1, thumb_len, cross_len - 2, thumb_color, thumb_color, thumb_color);
    } else {
        window_fill_rect(cross_start, track_start, cross_len, track_len, UI_RGB(UI_COLOR_SURFACE_PANEL));
        window_fill_rect(cross_start + 1, thumb_start, cross_len - 2, thumb_len, thumb_color, thumb_color, thumb_color);
    }
}

void development_2d_update(int x, int y, int w, int h) {
    if (w <= VIEW_SCROLLBAR_SIZE + VIEW_EDGE_GAP || h <= VIEW_SCROLLBAR_SIZE + VIEW_EDGE_GAP) return;
    int view_w = w - VIEW_SCROLLBAR_SIZE - VIEW_EDGE_GAP;
    int view_h = h - VIEW_SCROLLBAR_SIZE - VIEW_EDGE_GAP;
    int mx = window_mouse_x(), my = window_mouse_y();
    int inside_view = mx >= x && mx < x + view_w && my >= y && my < y + view_h;

    if (g_focus_scene_pending) {
        float min_x = FLT_MAX, min_y = FLT_MAX, max_x = -FLT_MAX, max_y = -FLT_MAX;
        for (int i = 0; i < scene_data_get_node_count(); i++) {
            if (!is_visible_2d_node(i, NULL, NULL)) continue;
            float wx, wy;
            world_xy(i, &wx, &wy);
            if (wx < min_x) min_x = wx;
            if (wx > max_x) max_x = wx;
            if (wy < min_y) min_y = wy;
            if (wy > max_y) max_y = wy;
        }
        if (min_x != FLT_MAX) {
            g_pan_offset_x = -((min_x + max_x) * 0.5f) * g_zoom;
            g_pan_offset_y = -((min_y + max_y) * 0.5f) * g_zoom;
        }
        g_focus_scene_pending = 0;
    }

    float camera_x = camera_world_x(), camera_y = camera_world_y();
    if (!g_horizontal_scroll.dragging && !g_vertical_scroll.dragging) expand_world_range(view_w, view_h);
    update_axis_scroll(&g_horizontal_scroll, 1, x, view_w, y + view_h,
                       VIEW_SCROLLBAR_SIZE, view_w, g_world_min_x, g_world_max_x, &camera_x);
    update_axis_scroll(&g_vertical_scroll, 0, y, view_h, x + view_w,
                       VIEW_SCROLLBAR_SIZE, view_h, g_world_min_y, g_world_max_y, &camera_y);
    g_pan_offset_x = -camera_x * g_zoom;
    g_pan_offset_y = -camera_y * g_zoom;

    if (!g_pan_active && inside_view && window_mouse_middle_just_pressed()) g_pan_active = 1;
    else if (g_pan_active && !window_mouse_middle_down()) g_pan_active = 0;
    if (g_pan_active) {
        g_pan_offset_x += (float)window_mouse_delta_x();
        g_pan_offset_y += (float)window_mouse_delta_y();
    }

    int fingers = window_touch_count();
    if (fingers >= 2) {
        int ax, ay, bx, by;
        window_touch_point(0, &ax, &ay);
        window_touch_point(1, &bx, &by);
        float cx = (float)(ax + bx) * 0.5f, cy = (float)(ay + by) * 0.5f;
        float dx = (float)(ax - bx), dy = (float)(ay - by);
        float dist = sqrtf(dx * dx + dy * dy);
        if (g_pinch_active && g_pinch_dist > 8.0f && dist > 8.0f) {
            float world_x = (g_pinch_mx - ((float)(x + view_w / 2) + g_pan_offset_x)) / g_zoom;
            float world_y = (g_pinch_my - ((float)(y + view_h / 2) + g_pan_offset_y)) / g_zoom;
            g_zoom *= dist / g_pinch_dist;
            if (g_zoom < ZOOM_MIN) g_zoom = ZOOM_MIN;
            if (g_zoom > ZOOM_MAX) g_zoom = ZOOM_MAX;
            g_pan_offset_x = cx - world_x * g_zoom - (float)(x + view_w / 2);
            g_pan_offset_y = cy - world_y * g_zoom - (float)(y + view_h / 2);
        }
        g_pinch_active = 1;
        g_pinch_dist = dist; g_pinch_mx = cx; g_pinch_my = cy;
        g_drag_mode = DRAG_NONE;
        g_touch_pan = 0;
    } else {
        g_pinch_active = 0;
    }
    if (g_touch_pan) {
        if (window_mouse_left_down() && fingers < 2) {
            g_pan_offset_x += (float)window_mouse_delta_x();
            g_pan_offset_y += (float)window_mouse_delta_y();
        } else g_touch_pan = 0;
    }

    int wheel = window_mouse_wheel_delta();
    if (wheel != 0 && inside_view) {
        float old_zoom = g_zoom;
        float world_x = ((float)mx - ((float)(x + view_w / 2) + g_pan_offset_x)) / old_zoom;
        float world_y = ((float)my - ((float)(y + view_h / 2) + g_pan_offset_y)) / old_zoom;
        g_zoom *= (wheel > 0) ? ZOOM_WHEEL_MULT : (1.0f / ZOOM_WHEEL_MULT);
        if (g_zoom < ZOOM_MIN) g_zoom = ZOOM_MIN;
        if (g_zoom > ZOOM_MAX) g_zoom = ZOOM_MAX;
        g_pan_offset_x = (float)mx - world_x * g_zoom - (float)(x + view_w / 2);
        g_pan_offset_y = (float)my - world_y * g_zoom - (float)(y + view_h / 2);
    }

    if (inside_view && window_mouse_left_just_pressed() && fingers < 2 &&
        !g_horizontal_scroll.dragging && !g_vertical_scroll.dragging) {
        int selected = scene_data_get_selected_index();
        int sx = 0, sy = 0;
        int selected_has_gizmo = 0;
        if (selected >= 0 && scene_data_is_selected(selected) && is_visible_2d_node(selected, NULL, NULL)) {
            float wx, wy;
            selected_has_gizmo = 1;
            world_xy(selected, &wx, &wy);
            development_2d_project(wx, wy, x, y, view_w, view_h, &sx, &sy);
        }
        int gizmo_axis = selected >= 0 && selected_has_gizmo ? gizmo_hit_axis(mx, my, sx, sy) : 0;
        if (gizmo_axis == 1) {
            g_drag_mode = DRAG_AXIS_X;
        } else if (gizmo_axis == 2) {
            g_drag_mode = DRAG_AXIS_Y;
        } else {
            int hit = hit_node(mx, my, x, y, view_w, view_h);
            if (hit >= 0) {
                if (!scene_data_is_selected(hit)) scene_data_select_index(hit);
                else scene_data_add_to_selection(hit);
                properties_panel_set_selected(hit);
                g_drag_mode = DRAG_MOVE;
            } else if (window_pointer_is_touch()) {
                g_touch_pan = 1;
            } else {
                scene_data_clear_selection();
                properties_panel_clear_selection();
                g_marquee_start_x = g_marquee_x = mx;
                g_marquee_start_y = g_marquee_y = my;
                g_drag_mode = DRAG_MARQUEE;
            }
        }
        development_2d_unproject(mx, my, x, y, view_w, view_h, &g_last_world_x, &g_last_world_y);
    }

    if (g_drag_mode == DRAG_MARQUEE && window_mouse_left_down()) {
        g_marquee_x = mx; g_marquee_y = my;
    } else if ((g_drag_mode == DRAG_MOVE || g_drag_mode == DRAG_AXIS_X || g_drag_mode == DRAG_AXIS_Y)
               && window_mouse_left_down()) {
        float world_x, world_y;
        development_2d_unproject(mx, my, x, y, view_w, view_h, &world_x, &world_y);
        float dx = world_x - g_last_world_x;
        float dy = world_y - g_last_world_y;
        if (g_drag_mode == DRAG_AXIS_X) dy = 0.0f;
        if (g_drag_mode == DRAG_AXIS_Y) dx = 0.0f;
        move_selected(dx, dy);
        g_last_world_x = world_x;
        g_last_world_y = world_y;
    }
    if (g_drag_mode != DRAG_NONE && !window_mouse_left_down()) {
        if (g_drag_mode == DRAG_MARQUEE) finish_marquee(x, y, view_w, view_h);
        g_drag_mode = DRAG_NONE;
    }

    if (inside_view && g_drag_mode == DRAG_NONE) {
        float step = window_key_down_shift() ? 10.0f : 1.0f;
        float dx = 0.0f, dy = 0.0f;
        if (window_key_just_pressed_left()) dx -= step;
        if (window_key_just_pressed_right()) dx += step;
        if (window_key_just_pressed_up()) dy -= step;
        if (window_key_just_pressed_down()) dy += step;
        if (dx != 0.0f || dy != 0.0f) move_selected(dx, dy);
    }

    expand_world_range(view_w, view_h);
}

static void draw_gizmo(int x, int y) {
    float fx = (float)x, fy = (float)y;
    vd_begin();
    vd_arrow(fx, fy, fx + (float)GIZMO_LENGTH, fy, 3.0f, 15.0f, 13.0f, AXIS_X_R, AXIS_X_G, AXIS_X_B, 1.0f);
    vd_arrow(fx, fy, fx, fy - (float)GIZMO_LENGTH, 3.0f, 15.0f, 13.0f, AXIS_Y_R, AXIS_Y_G, AXIS_Y_B, 1.0f);
    vd_circle(fx, fy, 4.5f, UI_RGB(UI_COLOR_TEXT_PRIMARY), 1.0f);
    vd_end();
}

static void draw_marquee(void) {
    int left = g_marquee_start_x < g_marquee_x ? g_marquee_start_x : g_marquee_x;
    int right = g_marquee_start_x > g_marquee_x ? g_marquee_start_x : g_marquee_x;
    int top = g_marquee_start_y < g_marquee_y ? g_marquee_start_y : g_marquee_y;
    int bottom = g_marquee_start_y > g_marquee_y ? g_marquee_start_y : g_marquee_y;
    if (right <= left || bottom <= top) return;
    window_fill_rect(left, top, right - left, 1, UI_RGB(UI_COLOR_SELECTION));
    window_fill_rect(left, bottom, right - left, 1, UI_RGB(UI_COLOR_SELECTION));
    window_fill_rect(left, top, 1, bottom - top, UI_RGB(UI_COLOR_SELECTION));
    window_fill_rect(right, top, 1, bottom - top, UI_RGB(UI_COLOR_SELECTION));
}

void development_2d_draw(int x, int y, int w, int h) {
    if (w <= VIEW_SCROLLBAR_SIZE + VIEW_EDGE_GAP || h <= VIEW_SCROLLBAR_SIZE + VIEW_EDGE_GAP) return;
    int view_w = w - VIEW_SCROLLBAR_SIZE - VIEW_EDGE_GAP;
    int view_h = h - VIEW_SCROLLBAR_SIZE - VIEW_EDGE_GAP;
    window_set_clip_rect(x, y, view_w, view_h);
    window_fill_rect(x, y, view_w, view_h, BG_R, BG_G, BG_B);
    int origin_x = x + view_w / 2 + (int)g_pan_offset_x;
    int origin_y = y + view_h / 2 + (int)g_pan_offset_y;
    int spacing = (int)((float)GRID_SPACING * g_zoom + 0.5f);
    if (spacing < 1) spacing = 1;
    int start_kx = (int)floorf((float)(x - origin_x) / (float)spacing) - 1;
    for (int k = start_kx; ; k++) {
        int gx = origin_x + k * spacing;
        if (gx > x + view_w) break;
        if (gx >= x) window_fill_rect(gx, y, 1, view_h, GRID_R, GRID_G, GRID_B);
    }
    int start_ky = (int)floorf((float)(y - origin_y) / (float)spacing) - 1;
    for (int k = start_ky; ; k++) {
        int gy = origin_y + k * spacing;
        if (gy > y + view_h) break;
        if (gy >= y) window_fill_rect(x, gy, view_w, 1, GRID_R, GRID_G, GRID_B);
    }
    window_fill_rect(x, origin_y - 1, view_w, 2, AXIS_X_R, AXIS_X_G, AXIS_X_B);
    window_fill_rect(origin_x - 1, y, 2, view_h, AXIS_Y_R, AXIS_Y_G, AXIS_Y_B);

    const project_settings_t *settings = current_project_get_settings();
    int reference_width = settings != NULL ? settings->display_width : 640;
    int reference_height = settings != NULL ? settings->display_height : 448;
    float frame_cx = 0.0f, frame_cy = 0.0f, frame_zoom = 1.0f;
    find_camera_2d(&frame_cx, &frame_cy, &frame_zoom);
    {
        float frame_w = (float)reference_width * g_zoom / frame_zoom, frame_h = (float)reference_height * g_zoom / frame_zoom;
        int fsx, fsy;
        development_2d_project(frame_cx, frame_cy, x, y, view_w, view_h, &fsx, &fsy);
        float left = (float)fsx - frame_w * 0.5f, top = (float)fsy - frame_h * 0.5f;
        vd_begin();
        vd_line(left, top, left + frame_w, top, 2.0f, UI_RGB(UI_COLOR_WARNING), 1.0f);
        vd_line(left + frame_w, top, left + frame_w, top + frame_h, 2.0f, UI_RGB(UI_COLOR_WARNING), 1.0f);
        vd_line(left + frame_w, top + frame_h, left, top + frame_h, 2.0f, UI_RGB(UI_COLOR_WARNING), 1.0f);
        vd_line(left, top + frame_h, left, top, 2.0f, UI_RGB(UI_COLOR_WARNING), 1.0f);
        vd_end();
    }

    for (int i = 0; i < scene_data_get_node_count(); i++) {
        node_type_t type = scene_data_get_type(i);
        const node_editor_registry_entry_t *ed = node_editor_registry_get(type);
        if (!ed || !ed->draw_2d) continue;
        const node_registry_entry_t *schema = node_registry_get(type);
        node_property_value_t *values = scene_data_get_values(i);
        if (!schema || !values) continue;
        node_property_value_t wv[WORLD_VALUES_MAX];
        ed->draw_2d(world_values(i, wv, schema->property_count), schema->property_count, x, y, view_w, view_h, scene_data_is_selected(i));
    }
    int selected = scene_data_get_selected_index();
    if (selected >= 0 && scene_data_is_selected(selected) && is_visible_2d_node(selected, NULL, NULL)) {
        float wx, wy;
        int sx, sy;
        world_xy(selected, &wx, &wy);
        development_2d_project(wx, wy, x, y, view_w, view_h, &sx, &sy);
        draw_gizmo(sx, sy);
    }
    if (g_drag_mode == DRAG_MARQUEE && window_mouse_left_down()) draw_marquee();
    window_clear_clip_rect();

    float cx = camera_world_x(), cy = camera_world_y();
    draw_axis_scrollbar(1, x, view_w, y + view_h, VIEW_SCROLLBAR_SIZE, view_w,
                        g_world_min_x, g_world_max_x, cx);
    draw_axis_scrollbar(0, y, view_h, x + view_w, VIEW_SCROLLBAR_SIZE, view_h,
                        g_world_min_y, g_world_max_y, cy);
    window_fill_rect(x, y + view_h + VIEW_SCROLLBAR_SIZE, w, VIEW_EDGE_GAP, UI_RGB(UI_COLOR_SURFACE_PANEL));
    window_fill_rect(x + view_w + VIEW_SCROLLBAR_SIZE, y, VIEW_EDGE_GAP, h - VIEW_EDGE_GAP, UI_RGB(UI_COLOR_SURFACE_PANEL));
    window_fill_rect(x + view_w, y + view_h, VIEW_SCROLLBAR_SIZE, VIEW_SCROLLBAR_SIZE, UI_RGB(UI_COLOR_SURFACE_PANEL));
}

void development_2d_project(float world_x, float world_y,
                          int cam_x, int cam_y, int cam_w, int cam_h,
                          int *out_screen_x, int *out_screen_y) {
    int origin_x = cam_x + cam_w / 2 + (int)g_pan_offset_x;
    int origin_y = cam_y + cam_h / 2 + (int)g_pan_offset_y;
    *out_screen_x = origin_x + (int)(world_x * g_zoom);
    *out_screen_y = origin_y + (int)(world_y * g_zoom);
}

void development_2d_unproject(int screen_x, int screen_y,
                            int cam_x, int cam_y, int cam_w, int cam_h,
                            float *out_world_x, float *out_world_y) {
    int origin_x = cam_x + cam_w / 2 + (int)g_pan_offset_x;
    int origin_y = cam_y + cam_h / 2 + (int)g_pan_offset_y;
    if (out_world_x) *out_world_x = ((float)screen_x - origin_x) / g_zoom;
    if (out_world_y) *out_world_y = ((float)screen_y - origin_y) / g_zoom;
}

float development_2d_get_zoom(void) { return g_zoom; }
