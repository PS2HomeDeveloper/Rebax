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
#include <stdlib.h>
#include <string.h>

#include "app/i18n.h"
#include "editor/dialogs/file_manager.h"
#include "editor/panels/properties.h"
#include "editor/ui/common.h"
#include "editor/ui/kit.h"
#include "editor/ui/scrollbar.h"
#include "editor/ui/shape_icons.h"
#include "editor/ui/text_field.h"
#include "editor/ui/theme.h"
#include "editor/ui/vector_draw.h"
#include "filesystem/path_utils.h"
#include "formats/image_formats.h"
#include "formats/model_formats.h"
#include "nodes/node_registry.h"
#include "platform/common/window.h"
#include "project/current_project.h"
#include "scene/current_scene.h"
#include "scene/scene_data.h"

#define TITLE_HEIGHT     34
#define SECTION_HEIGHT   30
#define SUB_HEIGHT       26
#define TAP_SLOP         8
#define ROW_HEIGHT       30
#define ROW_PAD          10
#define FIELD_HEIGHT     22
#define MAX_ROWS         64
#define MAX_SECTIONS     16
#define MAX_FOLDS        96
#define POPUP_ITEM_H     32
#define POPUP_ICON       22
#define SWATCH_SIZE      22
#define PALETTE_COLUMNS  8
#define PALETTE_ROWS     4
#define PALETTE_CELL     26
#define MAX_CHOICES      16
#define PI_F 3.14159265358979323846f

typedef enum { ROW_TEXT, ROW_ANGLE, ROW_ENUM, ROW_COLOR, ROW_BOOL, ROW_ASSET } row_kind_t;

typedef struct {
    int property;
    row_kind_t kind;
    const char *sub;
    text_field_t field;
} row_t;

typedef struct {
    char name[40];
    int order;
    int row_start;
    int row_count;
    int collapsed;
    int first_property;
} section_t;

typedef struct {
    int type;
    char name[40];
    int collapsed;
} fold_t;

typedef struct {
    int node_index;
    int property_index;
} asset_pick_context_t;

typedef struct {
    char text[48];
    int disabled;
} choice_t;

typedef enum { POPUP_NONE, POPUP_ENUM, POPUP_COLOR } popup_kind_t;

static const unsigned char k_palette[PALETTE_ROWS * PALETTE_COLUMNS][3] = {
    { 255, 255, 255 }, { 220, 220, 224 }, { 180, 184, 192 }, { 140, 144, 152 }, { 100, 104, 112 }, { 64, 66, 74 }, { 32, 33, 38 }, { 0, 0, 0 },
    { 232, 72, 72 }, { 240, 128, 64 }, { 240, 192, 64 }, { 232, 226, 80 }, { 140, 210, 70 }, { 70, 190, 110 }, { 64, 200, 190 }, { 70, 170, 235 },
    { 70, 120, 235 }, { 110, 90, 230 }, { 170, 90, 220 }, { 225, 90, 190 }, { 235, 100, 140 }, { 150, 100, 70 }, { 110, 70, 50 }, { 70, 50, 40 },
    { 255, 214, 214 }, { 255, 228, 200 }, { 255, 244, 200 }, { 220, 244, 210 }, { 200, 240, 236 }, { 206, 224, 255 }, { 226, 214, 255 }, { 255, 214, 240 }
};

static int g_selected_node_index = -1;
static row_t g_rows[MAX_ROWS];
static int g_row_count = 0;
static section_t g_sections[MAX_SECTIONS];
static int g_section_count = 0;
static fold_t g_folds[MAX_FOLDS];
static int g_fold_count = 0;
static int g_scroll_offset = 0;
static int g_scroll_dragging = 0;
static popup_kind_t g_popup = POPUP_NONE;
static int g_popup_row = -1;
static char g_title[96];

static int g_section_y[MAX_SECTIONS];
static int g_row_y[MAX_ROWS];
static int g_row_head_y[MAX_ROWS];
static int g_press_down, g_press_x, g_press_y, g_press_moved, g_tap;
static int g_scrub_row = -1;
static int g_scrub_x0, g_scrub_y0, g_scrub_started;
static float g_scrub_value0;

#define LAYOUT_HIDDEN (-1000000)
#define LAYOUT_IS_HIDDEN(v) ((v) < -100000)
#define SCRUB_START_PX 6

static int is_default_collapsed(const char *name) {
    static const char *const names[] = { "Raw Image", "Textures", "Region", "Frames" };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (strcmp(name, names[i]) == 0) return 1;
    return 0;
}

static int property_visible(const node_registry_entry_t *entry, const node_property_value_t *values, int index) {
    const char *rule = entry->properties[index].show_if;
    const char *eq;
    char name[48];
    size_t len;
    if (rule == NULL) return 1;
    eq = strchr(rule, '=');
    if (eq == NULL) return 1;
    len = (size_t)(eq - rule);
    if (len >= sizeof(name)) return 1;
    memcpy(name, rule, len);
    name[len] = '\0';
    for (int j = 0; j < entry->property_count; j++) {
        if (strcmp(entry->properties[j].name, name) != 0) continue;
        if (eq[1] == '*') return values[j].s != NULL && values[j].s[0] != '\0';
        for (const char *p = eq + 1; *p != '\0';) {
            if (atoi(p) == values[j].i) return 1;
            p = strchr(p, ',');
            if (p == NULL) break;
            p++;
        }
        return 0;
    }
    return 1;
}

static void section_top(const node_property_t *prop, char *out, size_t size) {
    const char *name = prop->section != NULL ? prop->section : "General";
    const char *slash = strchr(name, '/');
    size_t n = slash != NULL ? (size_t)(slash - name) : strlen(name);
    if (n >= size) n = size - 1;
    memcpy(out, name, n);
    out[n] = '\0';
}

static const char *section_sub(const node_property_t *prop) {
    const char *slash = prop->section != NULL ? strchr(prop->section, '/') : NULL;
    return slash != NULL ? slash + 1 : NULL;
}

static void track_press(void) {
    int down = window_mouse_left_down(), mx = window_mouse_x(), my = window_mouse_y();
    if (window_mouse_left_just_pressed()) { g_press_x = mx; g_press_y = my; g_press_moved = 0; }
    if (down && (abs(mx - g_press_x) > TAP_SLOP || abs(my - g_press_y) > TAP_SLOP)) g_press_moved = 1;
    g_tap = g_press_down && !down && !g_press_moved;
    g_press_down = down;
}

static const char *row_label(const node_property_t *prop, const char *section, char *out, size_t size) {
    size_t n = section != NULL ? strlen(section) : 0;
    if (n > 0 && strncmp(prop->name, section, n) == 0 && prop->name[n] == ' ' && prop->name[n + 1] != '\0') {
        snprintf(out, size, "%s", prop->name + n + 1);
        return out;
    }
    return prop->name;
}

static int fold_lookup(int type, const char *name) {
    for (int i = 0; i < g_fold_count; i++)
        if (g_folds[i].type == type && strcmp(g_folds[i].name, name) == 0) return g_folds[i].collapsed;
    return is_default_collapsed(name);
}

static void fold_store(int type, const char *name, int collapsed) {
    for (int i = 0; i < g_fold_count; i++) {
        if (g_folds[i].type == type && strcmp(g_folds[i].name, name) == 0) {
            g_folds[i].collapsed = collapsed;
            return;
        }
    }
    if (g_fold_count >= MAX_FOLDS) return;
    g_folds[g_fold_count].type = type;
    snprintf(g_folds[g_fold_count].name, sizeof(g_folds[g_fold_count].name), "%s", name);
    g_folds[g_fold_count].collapsed = collapsed;
    g_fold_count++;
}

static int parse_choices(const char *choices, choice_t *out, int max) {
    int count = 0;
    const char *p = choices;
    if (choices == NULL) return 0;
    while (*p != '\0' && count < max) {
        const char *end = strchr(p, '|');
        size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
        int disabled = 0;
        if (len > 0 && *p == '~') {
            disabled = 1;
            p++;
            len--;
        }
        if (len >= sizeof(out[count].text)) len = sizeof(out[count].text) - 1;
        memcpy(out[count].text, p, len);
        out[count].text[len] = '\0';
        out[count].disabled = disabled;
        count++;
        if (end == NULL) break;
        p = end + 1;
    }
    return count;
}

static int parse_property_choices(const node_property_t *prop, choice_t *out, int max) {
    int count = parse_choices(prop->choices, out, max);
    const project_settings_t *settings = current_project_get_settings();
    if (count > 0 && settings != NULL && settings->type != PROJECT_TYPE_MODERN && strcmp(out[count - 1].text, "Import model") == 0) count--;
    return count;
}

static int property_is_shape(const node_property_t *prop) {
    return prop->name != NULL && strcmp(prop->name, "Shape") == 0;
}

static void format_value(const node_property_t *prop, row_kind_t kind, const node_property_value_t *value, char *out, int size) {
    switch (kind) {
        case ROW_ANGLE:
            snprintf(out, (size_t)size, "%.1f", value->f * 180.0f / PI_F);
            break;
        case ROW_COLOR:
            snprintf(out, (size_t)size, "%06X", (unsigned)value->i & 0xFFFFFFu);
            break;
        default:
            if (prop->type == NODE_PROPERTY_TYPE_FLOAT) snprintf(out, (size_t)size, "%.3f", value->f);
            else if (prop->type == NODE_PROPERTY_TYPE_INT) snprintf(out, (size_t)size, "%d", value->i);
            else snprintf(out, (size_t)size, "%s", value->s ? value->s : "");
            break;
    }
}

static void free_rows(void) {
    for (int i = 0; i < g_row_count; i++) text_field_free(&g_rows[i].field);
    g_row_count = 0;
    g_section_count = 0;
    g_scrub_row = -1;
}

static row_kind_t kind_of(const node_property_t *prop) {
    if (prop->is_asset_path) return ROW_ASSET;
    switch (prop->kind) {
        case NODE_PROPERTY_KIND_ENUM: return ROW_ENUM;
        case NODE_PROPERTY_KIND_COLOR: return ROW_COLOR;
        case NODE_PROPERTY_KIND_ANGLE: return ROW_ANGLE;
        case NODE_PROPERTY_KIND_BOOL: return ROW_BOOL;
        default: return ROW_TEXT;
    }
}

static void rebuild_rows(void) {
    int type;
    const char *node_name;
    const node_registry_entry_t *entry;
    node_property_value_t *values;
    int order_index[MAX_SECTIONS];
    free_rows();
    g_popup = POPUP_NONE;
    if (g_selected_node_index < 0) return;
    type = (int)scene_data_get_type(g_selected_node_index);
    node_name = scene_data_get_name(g_selected_node_index);
    entry = node_registry_get((node_type_t)type);
    values = scene_data_get_values(g_selected_node_index);
    snprintf(g_title, sizeof(g_title), "%s (%s)", node_name ? node_name : "?", entry ? entry->name : "?");
    if (entry == NULL || entry->property_count <= 0 || entry->properties == NULL || values == NULL) return;

    for (int i = 0; i < entry->property_count && i < MAX_ROWS; i++) {
        const node_property_t *prop = &entry->properties[i];
        char section_name[40];
        int s = -1;
        section_top(prop, section_name, sizeof(section_name));
        if (prop->kind == NODE_PROPERTY_KIND_HIDDEN) continue;
        for (int k = 0; k < g_section_count; k++)
            if (strcmp(g_sections[k].name, section_name) == 0) { s = k; break; }
        if (s < 0 && g_section_count < MAX_SECTIONS) {
            s = g_section_count++;
            snprintf(g_sections[s].name, sizeof(g_sections[s].name), "%s", section_name);
            g_sections[s].order = prop->section_order;
            g_sections[s].first_property = i;
            g_sections[s].collapsed = fold_lookup(type, section_name);
            g_sections[s].row_count = 0;
        }
    }
    for (int i = 0; i < g_section_count; i++) order_index[i] = i;
    for (int i = 1; i < g_section_count; i++) {
        int v = order_index[i], j = i - 1;
        while (j >= 0 && (g_sections[order_index[j]].order > g_sections[v].order ||
                          (g_sections[order_index[j]].order == g_sections[v].order &&
                           g_sections[order_index[j]].first_property > g_sections[v].first_property))) {
            order_index[j + 1] = order_index[j];
            j--;
        }
        order_index[j + 1] = v;
    }
    {
        section_t sorted[MAX_SECTIONS];
        for (int i = 0; i < g_section_count; i++) sorted[i] = g_sections[order_index[i]];
        memcpy(g_sections, sorted, sizeof(section_t) * (size_t)g_section_count);
    }
    for (int s = 0; s < g_section_count; s++) {
        g_sections[s].row_start = g_row_count;
        for (int i = 0; i < entry->property_count && i < MAX_ROWS; i++) {
            const node_property_t *prop = &entry->properties[i];
            char section_name[40];
            row_t *row;
            section_top(prop, section_name, sizeof(section_name));
            if (prop->kind == NODE_PROPERTY_KIND_HIDDEN || prop->is_asset_path == 2 || strcmp(section_name, g_sections[s].name) != 0) continue;
            if (g_row_count >= MAX_ROWS) break;
            row = &g_rows[g_row_count++];
            row->property = i;
            row->kind = kind_of(prop);
            row->sub = section_sub(prop);
            text_field_init(&row->field);
            format_value(prop, row->kind, &values[i], row->field.text, TEXT_FIELD_MAX_LEN);
            row->field.cursor_pos = (int)strlen(row->field.text);
            g_sections[s].row_count++;
        }
    }
}

static int compute_layout(const node_registry_entry_t *entry, const node_property_value_t *values) {
    int y = 0;
    const char *last_sub;
    for (int s = 0; s < g_section_count; s++) {
        int visible_rows = 0;
        for (int r = 0; r < g_sections[s].row_count; r++) {
            int i = g_sections[s].row_start + r;
            if (property_visible(entry, values, g_rows[i].property)) visible_rows++;
            else g_row_y[i] = LAYOUT_HIDDEN;
        }
        if (visible_rows == 0) {
            g_section_y[s] = LAYOUT_HIDDEN;
            for (int r = 0; r < g_sections[s].row_count; r++) g_row_y[g_sections[s].row_start + r] = LAYOUT_HIDDEN;
            continue;
        }
        g_section_y[s] = y;
        y += SECTION_HEIGHT;
        last_sub = NULL;
        for (int r = 0; r < g_sections[s].row_count; r++) {
            int i = g_sections[s].row_start + r;
            g_row_head_y[i] = LAYOUT_HIDDEN;
            if (!property_visible(entry, values, g_rows[i].property) || g_sections[s].collapsed) { g_row_y[i] = LAYOUT_HIDDEN; continue; }
            if (g_rows[i].sub != NULL && (last_sub == NULL || strcmp(last_sub, g_rows[i].sub) != 0)) {
                g_row_head_y[i] = y;
                y += SUB_HEIGHT;
            }
            last_sub = g_rows[i].sub;
            g_row_y[i] = y;
            y += ROW_HEIGHT;
        }
        y += 4;
    }
    return y;
}

void properties_panel_set_selected(int node_index) {
    g_selected_node_index = node_index;
    g_scroll_offset = 0;
    rebuild_rows();
}

void properties_panel_clear_selection(void) {
    g_selected_node_index = -1;
    g_scroll_offset = 0;
    g_scroll_dragging = 0;
    g_popup = POPUP_NONE;
    free_rows();
}

static void on_asset_picked(const char *picked_path, void *user_data) {
    asset_pick_context_t *ctx = (asset_pick_context_t *)user_data;
    if (picked_path != NULL && ctx->node_index == g_selected_node_index) {
        node_property_value_t *values = scene_data_get_values(ctx->node_index);
        if (values != NULL) {
            free(values[ctx->property_index].s);
            values[ctx->property_index].s = strdup(picked_path);
            current_scene_mark_dirty();
            rebuild_rows();
        }
    }
    free(ctx);
}

static void open_asset_picker(int property_index, int asset_kind) {
    asset_pick_context_t *ctx;
    if (file_manager_is_open()) return;
    ctx = malloc(sizeof(asset_pick_context_t));
    if (ctx == NULL) return;
    ctx->node_index = g_selected_node_index;
    ctx->property_index = property_index;
    if (asset_kind == 2)
        file_manager_open(FILE_MANAGER_ROOT_ASSETS, FILE_MANAGER_MODE_PICK_FILE,
                          model_formats_extensions(), model_formats_count(), on_asset_picked, ctx);
    else
        file_manager_open(FILE_MANAGER_ROOT_ASSETS, FILE_MANAGER_MODE_PICK_FILE,
                          image_formats_extensions(current_project_get_settings()->type),
                          image_formats_count(current_project_get_settings()->type), on_asset_picked, ctx);
}

static int import_property_for(const node_registry_entry_t *entry, int choice_property, int item) {
    const char *name = entry->properties[choice_property].name;
    char rule[48];
    snprintf(rule, sizeof(rule), "%s=%d", name, item);
    for (int j = 0; j < entry->property_count; j++) {
        const node_property_t *p = &entry->properties[j];
        if (p->is_asset_path == 2 && p->show_if != NULL && strcmp(p->show_if, rule) == 0) return j;
    }
    return -1;
}

static int value_column_width(int w) {
    int v = w * 46 / 100;
    if (v < 104) v = 104;
    if (v > 190) v = 190;
    return v;
}

static void popup_rect(int row_index, int panel_x, int panel_y, int panel_w, int panel_h, int list_y, int *px, int *py, int *pw, int *ph,
                       int count) {
    int value_w = value_column_width(panel_w);
    int field_x = panel_x + panel_w - ROW_PAD - value_w;
    int row_screen_y = list_y + g_row_y[row_index] - g_scroll_offset;
    int width = g_popup == POPUP_COLOR ? PALETTE_COLUMNS * PALETTE_CELL + 12 : value_w + 24;
    int height = g_popup == POPUP_COLOR ? PALETTE_ROWS * PALETTE_CELL + 12 : count * POPUP_ITEM_H + 8;
    int x = field_x + value_w - width, y = row_screen_y + ROW_HEIGHT - 2;
    if (g_popup == POPUP_ENUM && width < 150) { width = 150; x = field_x + value_w - width; }
    if (y + height > panel_y + panel_h) y = row_screen_y - height + 2;
    if (y < panel_y) y = panel_y;
    if (x < panel_x + 4) x = panel_x + 4;
    if (x + width > panel_x + panel_w - 4) x = panel_x + panel_w - 4 - width;
    *px = x; *py = y; *pw = width; *ph = height;
}

static int update_popup(int x, int y, int w, int h, int list_y, node_property_value_t *values, const node_registry_entry_t *entry) {
    row_t *row;
    const node_property_t *prop;
    int px, py, pw, ph, mx = window_mouse_x(), my = window_mouse_y();
    int pressed = window_mouse_left_just_pressed();
    choice_t choices[MAX_CHOICES];
    int count = 0;
    if (g_popup == POPUP_NONE) return 0;
    if (g_popup_row < 0 || g_popup_row >= g_row_count) { g_popup = POPUP_NONE; return 0; }
    row = &g_rows[g_popup_row];
    prop = &entry->properties[row->property];
    if (g_popup == POPUP_ENUM) count = parse_property_choices(prop, choices, MAX_CHOICES);
    popup_rect(g_popup_row, x, y, w, h, list_y, &px, &py, &pw, &ph, count);
    if (!pressed) return 1;
    if (!ui_point_in_rect(mx, my, px, py, pw, ph)) {
        int value_w = value_column_width(w);
        int field_x = x + w - ROW_PAD - value_w;
        int row_y = list_y + g_row_y[g_popup_row] - g_scroll_offset;
        if (ui_point_in_rect(mx, my, field_x, row_y, value_w, ROW_HEIGHT)) { g_popup = POPUP_NONE; return 1; }
        g_popup = POPUP_NONE;
        return 0;
    }
    if (g_popup == POPUP_ENUM) {
        int item = (my - py - 4) / POPUP_ITEM_H;
        if (item >= 0 && item < count && !choices[item].disabled) {
            int import_index = import_property_for(entry, row->property, item);
            if (values[row->property].i != item) {
                values[row->property].i = item;
                current_scene_mark_dirty();
            }
            if (import_index >= 0) open_asset_picker(import_index, 2);
            g_popup = POPUP_NONE;
        }
    } else if (g_popup == POPUP_COLOR) {
        int column = (mx - px - 6) / PALETTE_CELL, line = (my - py - 6) / PALETTE_CELL;
        if (column >= 0 && column < PALETTE_COLUMNS && line >= 0 && line < PALETTE_ROWS) {
            const unsigned char *c = k_palette[line * PALETTE_COLUMNS + column];
            values[row->property].i = (c[0] << 16) | (c[1] << 8) | c[2];
            current_scene_mark_dirty();
            snprintf(row->field.text, TEXT_FIELD_MAX_LEN, "%06X", (unsigned)values[row->property].i);
            row->field.cursor_pos = (int)strlen(row->field.text);
            g_popup = POPUP_NONE;
        }
    }
    return 1;
}

static void apply_text_change(row_t *row, const node_property_t *prop, node_property_value_t *value) {
    switch (row->kind) {
        case ROW_ANGLE: {
            float radians = (float)atof(row->field.text) * PI_F / 180.0f;
            if (fabsf(radians - value->f) > 0.000001f) { value->f = radians; current_scene_mark_dirty(); }
            break;
        }
        case ROW_COLOR: {
            char *end = NULL;
            long parsed;
            if (strlen(row->field.text) != 6) break;
            parsed = strtol(row->field.text, &end, 16);
            if (end != NULL && *end == '\0' && (int)parsed != value->i) { value->i = (int)parsed; current_scene_mark_dirty(); }
            break;
        }
        default:
            if (prop->type == NODE_PROPERTY_TYPE_FLOAT) {
                float v = (float)atof(row->field.text);
                if (v != value->f) { value->f = v; current_scene_mark_dirty(); }
            } else if (prop->type == NODE_PROPERTY_TYPE_INT) {
                int v = atoi(row->field.text);
                if (v != value->i) { value->i = v; current_scene_mark_dirty(); }
            } else if (strcmp(row->field.text, value->s ? value->s : "") != 0) {
                free(value->s);
                value->s = strdup(row->field.text);
                current_scene_mark_dirty();
            }
            break;
    }
}

void properties_panel_update(int x, int y, int w, int h) {
    node_property_value_t *values;
    const node_registry_entry_t *entry;
    int list_y = y + TITLE_HEIGHT, viewport_h = h - TITLE_HEIGHT;
    int mx = window_mouse_x(), my = window_mouse_y();
    int value_w, content_h, any_field_focused = 0;
    track_press();
    if (g_selected_node_index < 0) return;
    values = scene_data_get_values(g_selected_node_index);
    entry = node_registry_get(scene_data_get_type(g_selected_node_index));
    if (values == NULL || entry == NULL) return;
    if (viewport_h < ROW_HEIGHT) viewport_h = ROW_HEIGHT;
    content_h = compute_layout(entry, values);
    if (update_popup(x, y, w, h, list_y, values, entry)) return;
    ui_scrollbar_update(&g_scroll_offset, &g_scroll_dragging, x, w, list_y, viewport_h, content_h, ROW_HEIGHT);
    content_h = compute_layout(entry, values);
    value_w = value_column_width(w);

    if (g_tap && ui_point_in_rect(mx, my, x, list_y, w - UI_SCROLLBAR_WIDTH, viewport_h)) {
        for (int s = 0; s < g_section_count; s++) {
            int sy = list_y + g_section_y[s] - g_scroll_offset;
            if (LAYOUT_IS_HIDDEN(g_section_y[s])) continue;
            if (ui_point_in_rect(mx, my, x + 4, sy, w - UI_SCROLLBAR_WIDTH - 8, SECTION_HEIGHT)) {
                g_sections[s].collapsed = !g_sections[s].collapsed;
                fold_store((int)scene_data_get_type(g_selected_node_index), g_sections[s].name, g_sections[s].collapsed);
                return;
            }
        }
    }

    for (int s = 0; s < g_section_count; s++) {
        if (g_sections[s].collapsed || LAYOUT_IS_HIDDEN(g_section_y[s])) continue;
        for (int r = 0; r < g_sections[s].row_count; r++) {
            int i = g_sections[s].row_start + r;
            row_t *row = &g_rows[i];
            const node_property_t *prop = &entry->properties[row->property];
            int row_y = list_y + g_row_y[i] - g_scroll_offset;
            int field_x = x + w - ROW_PAD - value_w, field_y = row_y + (ROW_HEIGHT - FIELD_HEIGHT) / 2;
            int in_view = row_y >= list_y - 2 && row_y + ROW_HEIGHT <= y + h + 2;
            int hover = in_view && ui_point_in_rect(mx, my, field_x, field_y, value_w, FIELD_HEIGHT);
            if (LAYOUT_IS_HIDDEN(g_row_y[i]) || row_y + ROW_HEIGHT < list_y || row_y >= y + h) continue;
            if (row->kind == ROW_ASSET) {
                if (hover && g_tap) open_asset_picker(row->property, prop->is_asset_path == 3 ? 1 : prop->is_asset_path);
                continue;
            }
            if (row->kind == ROW_ENUM) {
                if (hover && g_tap) { g_popup = POPUP_ENUM; g_popup_row = i; return; }
                continue;
            }
            if (row->kind == ROW_BOOL) {
                if (ui_point_in_rect(mx, my, field_x + value_w - 48, field_y, 48, FIELD_HEIGHT) && g_tap) {
                    values[row->property].i = !values[row->property].i;
                    current_scene_mark_dirty();
                }
                continue;
            }
            if (row->kind == ROW_COLOR) {
                if (ui_point_in_rect(mx, my, field_x, field_y, SWATCH_SIZE, FIELD_HEIGHT) && g_tap) {
                    g_popup = POPUP_COLOR; g_popup_row = i; return;
                }
            }
            {
                int text_x = row->kind == ROW_COLOR ? field_x + SWATCH_SIZE + 6 : field_x;
                int text_w = row->kind == ROW_COLOR ? value_w - SWATCH_SIZE - 6 : value_w;
                char previous[TEXT_FIELD_MAX_LEN];
                int changed;
                int scrubbable = row->kind == ROW_ANGLE || (row->kind == ROW_TEXT && prop->type != NODE_PROPERTY_TYPE_STRING);
                if (scrubbable && !row->field.focused) {
                    int over = ui_point_in_rect(mx, my, text_x, field_y, text_w, FIELD_HEIGHT);
                    if (g_scrub_row < 0 && over && window_mouse_left_just_pressed() && g_popup == POPUP_NONE) {
                        g_scrub_row = i; g_scrub_x0 = mx; g_scrub_y0 = my; g_scrub_started = 0;
                        g_scrub_value0 = prop->type == NODE_PROPERTY_TYPE_INT ? (float)values[row->property].i : values[row->property].f;
                    }
                    if (g_scrub_row == i) {
                        if (window_mouse_left_down()) {
                            int dx = mx - g_scrub_x0, dy = my - g_scrub_y0;
                            if (!g_scrub_started && abs(dy) > abs(dx) + SCRUB_START_PX) g_scrub_row = -1;
                            else if (!g_scrub_started && abs(dx) >= SCRUB_START_PX) g_scrub_started = 1;
                            if (g_scrub_started) {
                                float speed = 0.01f, base = fabsf(g_scrub_value0);
                                float next;
                                if (row->kind == ROW_ANGLE) speed = 0.5f * PI_F / 180.0f;
                                else if (prop->type == NODE_PROPERTY_TYPE_INT) speed = base >= 1000.0f ? 10.0f : (base >= 100.0f ? 2.0f : 0.25f);
                                else if (base >= 1000.0f) speed = 1.0f;
                                else if (base >= 100.0f) speed = 0.1f;
                                if (window_key_down_shift()) speed *= 0.1f;
                                next = g_scrub_value0 + (float)(dx > 0 ? dx - SCRUB_START_PX : dx + SCRUB_START_PX) * speed;
                                if (prop->type == NODE_PROPERTY_TYPE_INT) {
                                    int v = (int)lroundf(next);
                                    if (v != values[row->property].i) { values[row->property].i = v; current_scene_mark_dirty(); }
                                } else if (next != values[row->property].f) {
                                    values[row->property].f = next;
                                    current_scene_mark_dirty();
                                }
                                format_value(prop, row->kind, &values[row->property], row->field.text, TEXT_FIELD_MAX_LEN);
                            }
                        } else {
                            if (!g_scrub_started) {
                                row->field.focused = 1;
                                row->field.cursor_pos = (int)strlen(row->field.text);
                            }
                            g_scrub_row = -1;
                        }
                        continue;
                    }
                }
                snprintf(previous, sizeof(previous), "%s", row->field.text);
                text_field_update(&row->field, text_x, field_y, text_w, FIELD_HEIGHT, text_w);
                changed = strcmp(previous, row->field.text) != 0;
                if (row->field.focused) any_field_focused = 1;
                if (!row->field.focused && !changed) {
                    format_value(prop, row->kind, &values[row->property], row->field.text, TEXT_FIELD_MAX_LEN);
                    row->field.cursor_pos = (int)strlen(row->field.text);
                    row->field.scroll_offset = 0;
                }
                if (changed) apply_text_change(row, prop, &values[row->property]);
            }
        }
    }
    if (any_field_focused) window_start_text_input();
    else window_stop_text_input();
}

static void draw_chevron(float cx, float cy, int open, int r, int g, int b) {
    if (open) vd_triangle(cx - 5.0f, cy - 2.5f, cx + 5.0f, cy - 2.5f, cx, cy + 3.5f, r, g, b, 1.0f);
    else vd_triangle(cx - 2.5f, cy - 5.0f, cx - 2.5f, cy + 5.0f, cx + 3.5f, cy, r, g, b, 1.0f);
}

static void draw_enum_button(int x, int y, int w, int h, const node_registry_entry_t *entry, const node_property_value_t *values, int property, int hover) {
    const node_property_t *prop = &entry->properties[property];
    int selected = values[property].i;
    int import_index;
    choice_t choices[MAX_CHOICES];
    int count = parse_property_choices(prop, choices, MAX_CHOICES);
    int shape = property_is_shape(prop);
    int text_x = x + 8;
    ui_color_t fill = hover ? UI_COLOR_HOVER_BLUE : UI_COLOR_SURFACE_CONTROL;
    ui_kit_rect(x, y, w, h, 4, fill.r, fill.g, fill.b);
    ui_kit_outline(x, y, w, h, 4, UI_RGB(UI_COLOR_SURFACE_BORDER));
    if (selected < 0 || selected >= count) selected = 0;
    if (shape) {
        shape_icons_draw(selected, (float)(x + 8 + POPUP_ICON / 2), (float)(y + h / 2), (float)POPUP_ICON - 4.0f, 1.0f);
        text_x += POPUP_ICON + 2;
    }
    if (count > 0) {
        char fitted[64];
        const char *label = tr(choices[selected].text);
        import_index = import_property_for(entry, property, selected);
        if (import_index >= 0 && values[import_index].s != NULL && values[import_index].s[0] != '\0') {
            const char *slash = strrchr(values[import_index].s, '/');
            const char *back = strrchr(values[import_index].s, '\\');
            if (back != NULL && (slash == NULL || back > slash)) slash = back;
            label = slash != NULL ? slash + 1 : values[import_index].s;
        }
        ui_kit_fit_text(label, 12, w - (text_x - x) - 24, fitted, sizeof(fitted));
        ui_kit_text(fitted, 12, text_x, y + (h - ui_kit_text_height(fitted, 12)) / 2, UI_RGB(UI_COLOR_TEXT_PRIMARY));
    }
    vd_begin();
    draw_chevron((float)(x + w - 12), (float)(y + h / 2), 1, UI_RGB(UI_COLOR_TEXT_MUTED));
    vd_end();
}

static void draw_toggle(int x, int y, int w, int h, int on) {
    int tw = 40, th = 20, tx = x + w - tw, ty = y + (h - th) / 2;
    ui_color_t track = on ? UI_COLOR_BUTTON_BLUE : UI_COLOR_SURFACE_BORDER;
    ui_kit_rect(tx, ty, tw, th, th / 2, track.r, track.g, track.b);
    vd_begin();
    vd_circle((float)(on ? tx + tw - th / 2 : tx + th / 2), (float)(ty + th / 2), (float)th / 2 - 3.0f, 245, 246, 250, 1.0f);
    vd_end();
}

static void draw_popup(int x, int y, int w, int h, int list_y, node_property_value_t *values, const node_registry_entry_t *entry) {
    row_t *row;
    const node_property_t *prop;
    choice_t choices[MAX_CHOICES];
    int px, py, pw, ph, count = 0, mx = window_mouse_x(), my = window_mouse_y();
    if (g_popup == POPUP_NONE || g_popup_row < 0 || g_popup_row >= g_row_count) return;
    row = &g_rows[g_popup_row];
    prop = &entry->properties[row->property];
    if (g_popup == POPUP_ENUM) count = parse_property_choices(prop, choices, MAX_CHOICES);
    popup_rect(g_popup_row, x, y, w, h, list_y, &px, &py, &pw, &ph, count);
    window_clear_clip_rect();
    ui_kit_rect(px + 2, py + 3, pw, ph, 6, 0, 0, 0);
    ui_kit_rect(px, py, pw, ph, 6, UI_RGB(UI_COLOR_SURFACE_RAISED));
    ui_kit_outline(px, py, pw, ph, 6, UI_RGB(UI_COLOR_BORDER_STRONG));
    if (g_popup == POPUP_ENUM) {
        int shape = property_is_shape(prop);
        for (int i = 0; i < count; i++) {
            int iy = py + 4 + i * POPUP_ITEM_H;
            int hover = ui_point_in_rect(mx, my, px + 4, iy, pw - 8, POPUP_ITEM_H) && !choices[i].disabled;
            float alpha = choices[i].disabled ? 0.45f : 1.0f;
            ui_color_t text = choices[i].disabled ? UI_COLOR_TEXT_DISABLED : UI_COLOR_TEXT_PRIMARY;
            int text_x = px + 12;
            if (hover) ui_kit_rect(px + 4, iy, pw - 8, POPUP_ITEM_H, 4, UI_RGB(UI_COLOR_HOVER_BLUE));
            if (i == values[row->property].i) ui_kit_rect(px + 4, iy + 6, 3, POPUP_ITEM_H - 12, 1, UI_RGB(UI_COLOR_ACCENT_BRIGHT));
            if (shape) {
                shape_icons_draw(i, (float)(px + 12 + POPUP_ICON / 2), (float)(iy + POPUP_ITEM_H / 2), (float)POPUP_ICON, alpha);
                text_x += POPUP_ICON + 8;
            }
            ui_kit_text(tr(choices[i].text), 13, text_x, iy + (POPUP_ITEM_H - ui_kit_text_height(choices[i].text, 13)) / 2, UI_RGB(text));
        }
    } else if (g_popup == POPUP_COLOR) {
        for (int line = 0; line < PALETTE_ROWS; line++) {
            for (int column = 0; column < PALETTE_COLUMNS; column++) {
                const unsigned char *c = k_palette[line * PALETTE_COLUMNS + column];
                int cx = px + 6 + column * PALETTE_CELL, cy = py + 6 + line * PALETTE_CELL;
                int current = (values[row->property].i & 0xFFFFFF) == ((c[0] << 16) | (c[1] << 8) | c[2]);
                ui_kit_rect(cx + 2, cy + 2, PALETTE_CELL - 4, PALETTE_CELL - 4, 4, c[0], c[1], c[2]);
                if (current) ui_kit_outline(cx, cy, PALETTE_CELL, PALETTE_CELL, 5, UI_RGB(UI_COLOR_ACCENT_BRIGHT));
                else if (ui_point_in_rect(mx, my, cx, cy, PALETTE_CELL, PALETTE_CELL)) ui_kit_outline(cx, cy, PALETTE_CELL, PALETTE_CELL, 5, UI_RGB(UI_COLOR_TEXT_MUTED));
            }
        }
    }
}

void properties_panel_draw(int x, int y, int w, int h) {
    node_property_value_t *values;
    const node_registry_entry_t *entry;
    int list_y = y + TITLE_HEIGHT, viewport_h = h - TITLE_HEIGHT;
    int value_w = value_column_width(w), content_h;
    int mx = window_mouse_x(), my = window_mouse_y();
    if (g_selected_node_index < 0) return;
    values = scene_data_get_values(g_selected_node_index);
    entry = node_registry_get(scene_data_get_type(g_selected_node_index));
    if (values == NULL || entry == NULL) return;
    if (viewport_h < ROW_HEIGHT) viewport_h = ROW_HEIGHT;
    content_h = compute_layout(entry, values);

    {
        char fitted[96];
        ui_kit_fit_text(tr(g_title), 15, w - ROW_PAD * 2, fitted, sizeof(fitted));
        ui_kit_text(fitted, 15, x + ROW_PAD, y + (TITLE_HEIGHT - ui_kit_text_height(fitted, 15)) / 2, UI_RGB(UI_COLOR_TEXT_BRIGHT));
    }

    window_set_clip_rect(x, list_y, w, viewport_h);
    for (int s = 0; s < g_section_count; s++) {
        int sy = list_y + g_section_y[s] - g_scroll_offset;
        int hover = ui_point_in_rect(mx, my, x + 4, sy, w - UI_SCROLLBAR_WIDTH - 8, SECTION_HEIGHT) && g_popup == POPUP_NONE;
        ui_color_t bar = hover ? UI_COLOR_SURFACE_RAISED : UI_COLOR_SURFACE_CONTROL;
        if (LAYOUT_IS_HIDDEN(g_section_y[s])) continue;
        if (sy + SECTION_HEIGHT >= list_y && sy <= y + h) {
            ui_kit_rect(x + 4, sy + 1, w - UI_SCROLLBAR_WIDTH - 8, SECTION_HEIGHT - 2, 5, bar.r, bar.g, bar.b);
            vd_begin();
            draw_chevron((float)(x + 18), (float)(sy + SECTION_HEIGHT / 2), !g_sections[s].collapsed, UI_RGB(UI_COLOR_TEXT_MUTED));
            vd_end();
            ui_kit_text(tr(g_sections[s].name), 13, x + 32, sy + (SECTION_HEIGHT - ui_kit_text_height(g_sections[s].name, 13)) / 2, UI_RGB(UI_COLOR_TEXT_BRIGHT));
        }
        if (g_sections[s].collapsed) continue;
        for (int r = 0; r < g_sections[s].row_count; r++) {
            int i = g_sections[s].row_start + r;
            row_t *row = &g_rows[i];
            const node_property_t *prop = &entry->properties[row->property];
            int row_y = list_y + g_row_y[i] - g_scroll_offset;
            int field_x = x + w - ROW_PAD - value_w, field_y = row_y + (ROW_HEIGHT - FIELD_HEIGHT) / 2;
            int hover_field = ui_point_in_rect(mx, my, field_x, field_y, value_w, FIELD_HEIGHT) && g_popup == POPUP_NONE;
            char fitted[64], label_buffer[64];
            const char *label;
            if (LAYOUT_IS_HIDDEN(g_row_y[i]) || row_y + ROW_HEIGHT < list_y || row_y > y + h) continue;
            if (!LAYOUT_IS_HIDDEN(g_row_head_y[i])) {
                int hy = list_y + g_row_head_y[i] - g_scroll_offset;
                ui_kit_text(tr(row->sub), 12, x + ROW_PAD + 6, hy + (SUB_HEIGHT - ui_kit_text_height(row->sub, 12)) / 2 + 2, UI_RGB(UI_COLOR_TEXT_BRIGHT));
                ui_kit_rect(x + ROW_PAD + 6, hy + SUB_HEIGHT - 2, w - UI_SCROLLBAR_WIDTH - ROW_PAD * 2 - 8, 1, 0, UI_COLOR_SURFACE_BORDER.r, UI_COLOR_SURFACE_BORDER.g, UI_COLOR_SURFACE_BORDER.b);
            }
            label = row_label(prop, row->sub != NULL ? row->sub : g_sections[s].name, label_buffer, sizeof(label_buffer));
            ui_kit_fit_text(tr(label), 12, field_x - x - ROW_PAD * 2, fitted, sizeof(fitted));
            ui_kit_text(fitted, 12, x + ROW_PAD + 6, row_y + (ROW_HEIGHT - ui_kit_text_height(fitted, 12)) / 2, UI_RGB(UI_COLOR_TEXT_MUTED));
            switch (row->kind) {
                case ROW_ASSET: {
                    ui_color_t fill = hover_field ? UI_COLOR_BUTTON_BLUE : UI_COLOR_SURFACE_CONTROL;
                    const char *path = values[row->property].s;
                    int idle = prop->is_asset_path == 3;
                    const char *label = (path != NULL && path[0] != '\0') ? path_utils_basename(path) : tr(idle ? "Not used yet" : "Browse...");
                    char text[64];
                    ui_kit_rect(field_x, field_y, value_w, FIELD_HEIGHT, 4, fill.r, fill.g, fill.b);
                    ui_kit_outline(field_x, field_y, value_w, FIELD_HEIGHT, 4, UI_RGB(UI_COLOR_SURFACE_BORDER));
                    ui_kit_fit_text(label, 12, value_w - 14, text, sizeof(text));
                    ui_kit_text(text, 12, field_x + (value_w - ui_kit_text_width(text, 12)) / 2, field_y + (FIELD_HEIGHT - ui_kit_text_height(text, 12)) / 2,
                                idle ? UI_RGB(UI_COLOR_TEXT_MUTED) : UI_RGB(UI_COLOR_TEXT_PRIMARY));
                    break;
                }
                case ROW_ENUM:
                    draw_enum_button(field_x, field_y, value_w, FIELD_HEIGHT, entry, values, row->property, hover_field || (g_popup == POPUP_ENUM && g_popup_row == i));
                    break;
                case ROW_BOOL:
                    draw_toggle(field_x, row_y, value_w, ROW_HEIGHT, values[row->property].i);
                    break;
                case ROW_COLOR: {
                    int color = values[row->property].i;
                    ui_kit_rect(field_x, field_y, SWATCH_SIZE, FIELD_HEIGHT, 4, (color >> 16) & 255, (color >> 8) & 255, color & 255);
                    ui_kit_outline(field_x, field_y, SWATCH_SIZE, FIELD_HEIGHT, 4, UI_RGB(UI_COLOR_BORDER_STRONG));
                    text_field_draw(&row->field, field_x + SWATCH_SIZE + 6, field_y, value_w - SWATCH_SIZE - 6, FIELD_HEIGHT, 12);
                    break;
                }
                default:
                    text_field_draw(&row->field, field_x, field_y, value_w, FIELD_HEIGHT, 12);
                    break;
            }
        }
    }
    window_clear_clip_rect();
    ui_scrollbar_draw(g_scroll_offset, x, w, list_y, viewport_h, content_h);
    draw_popup(x, y, w, h, list_y, values, entry);
}

void properties_panel_shutdown(void) {
    properties_panel_clear_selection();
}
