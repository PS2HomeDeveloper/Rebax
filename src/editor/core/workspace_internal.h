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

#ifndef WORKSPACE_INTERNAL_H
#define WORKSPACE_INTERNAL_H

#include "editor/core/workspace.h"
#include "editor/ui/tabs.h"

#define TOOLBAR_HEIGHT 40
#define STATUS_HEIGHT 22
#define PANEL_PAD 2
#define TAB_BAR_HEIGHT 28
#define BOTTOM_MIN_H (TAB_BAR_HEIGHT + PANEL_PAD * 2 + 2)
#define SCENE_TABS_BAR_HEIGHT TAB_BAR_HEIGHT
#define CAMERA_TOP_BAR_HEIGHT TAB_BAR_HEIGHT
#define SPLITTER_THICKNESS 6
#define CAMERA_MIN_W 200
#define CAMERA_MIN_H 150

typedef struct { int x, y, w, h; } workspace_rect_t;

typedef enum { PANEL_SCENE, PANEL_FILES, PANEL_PROPERTIES, PANEL_COUNT } editor_panel_t;

typedef enum {
    PANEL_REGION_LEFT_TOP,
    PANEL_REGION_RIGHT_TOP,
    PANEL_REGION_LEFT_BOTTOM,
    PANEL_REGION_RIGHT_BOTTOM,
    PANEL_REGION_COUNT
} panel_region_t;

typedef enum { CAMERA_TAB_3D, CAMERA_TAB_2D, CAMERA_TAB_SCRIPT, CAMERA_TAB_COUNT } camera_tab_t;

typedef enum {
    SPLITTER_NONE = -1,
    SPLITTER_LEFT_RIGHT_COL,
    SPLITTER_CENTER_RIGHT_COL,
    SPLITTER_LEFT_INNER,
    SPLITTER_RIGHT_INNER,
    SPLITTER_CAMERA_BOTTOM
} splitter_id_t;

typedef struct {
    int left_width;
    int right_width;
    int left_split_y;
    int right_split_y;
    int bottom_height;
    splitter_id_t dragging;
    splitter_id_t hovered;
    editor_camera_mode_t camera_mode;
    camera_tab_t camera_tab;
} workspace_state_t;

typedef struct {
    int x, w, top_y, top_h, scene_y, camera_y, view_y, view_h, bottom_y, bottom_h;
} center_geo_t;

extern workspace_state_t editor_workspace_state;

int editor_workspace_column_height(int window_h);
void editor_workspace_center_geometry(int window_w, int window_h, center_geo_t *g);

void editor_workspace_toolbar_shutdown(void);
int editor_workspace_toolbar_update(int window_w);
void editor_workspace_toolbar_draw(int window_w);

void editor_workspace_status_shutdown(void);
void editor_workspace_status_draw(int window_w, int window_h);

void editor_workspace_panels_init(const ui_tabs_style_t *style);
void editor_workspace_panels_shutdown(void);
int editor_workspace_panels_update(int window_w, int window_h);
void editor_workspace_panels_draw(int window_w, int window_h);
void editor_workspace_panels_save_arrangement(void);
void editor_workspace_panels_restore_arrangement(void);

void editor_workspace_scene_tabs_init(const ui_tabs_style_t *style);
void editor_workspace_scene_tabs_shutdown(void);
int editor_workspace_scene_tabs_update(const center_geo_t *g);
void editor_workspace_scene_tabs_draw(const center_geo_t *g);

void editor_workspace_layout_restore_panels(void);
void editor_workspace_layout_save_panels(void);
void editor_workspace_layout_tick(void);

#endif
