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

#include <stdlib.h>
#include <string.h>

#include "editor/panels/properties.h"
#include "platform/common/window.h"
#include "scene/current_scene.h"
#include "scene/scene_data.h"
#include "scene/scene_history.h"

#define HISTORY_MAX 100
#define HISTORY_BUFFER (256 * 1024)

static char *g_states[HISTORY_MAX];
static int g_count = 0;
static int g_cur = -1;
static int g_saved = -1;
static int g_applying = 0;
static int g_last_was_drag = 0;

static char *snapshot(void) {
    static char buffer[HISTORY_BUFFER];
    int n = scene_data_serialize(buffer, sizeof(buffer));
    if (n < 0) return NULL;
    char *copy = malloc((size_t)n + 1);
    if (copy == NULL) return NULL;
    memcpy(copy, buffer, (size_t)n);
    copy[n] = '\0';
    return copy;
}

static void drop_from(int index) {
    for (int i = index; i < g_count; i++) { free(g_states[i]); g_states[i] = NULL; }
    if (index < g_count) g_count = index;
}

void scene_history_reset(void) {
    drop_from(0);
    g_cur = -1;
    g_saved = -1;
    g_last_was_drag = 0;
    char *first = snapshot();
    if (first == NULL) return;
    g_states[0] = first;
    g_count = 1;
    g_cur = 0;
    g_saved = 0;
}

void scene_history_record(void) {
    if (g_applying || g_cur < 0) return;
    char *now = snapshot();
    if (now == NULL) return;
    if (strcmp(now, g_states[g_cur]) == 0) { free(now); return; }
    int dragging = window_mouse_left_down();
    if (dragging && g_last_was_drag && g_cur > 0 && g_cur != g_saved && g_cur == g_count - 1) {
        free(g_states[g_cur]);
        g_states[g_cur] = now;
        return;
    }
    g_last_was_drag = dragging;
    if (g_saved > g_cur) g_saved = -1;
    drop_from(g_cur + 1);
    if (g_count == HISTORY_MAX) {
        free(g_states[0]);
        memmove(g_states, g_states + 1, sizeof(g_states[0]) * (HISTORY_MAX - 1));
        g_count--;
        g_cur--;
        if (g_saved >= 0) g_saved--;
    }
    g_states[g_count++] = now;
    g_cur = g_count - 1;
}

void scene_history_mark_saved(void) {
    g_saved = g_cur;
    g_last_was_drag = 0;
}

static int apply(int index) {
    int selected = scene_data_get_selected_index();
    g_applying = 1;
    scene_data_clear();
    int ok = scene_data_deserialize(g_states[index]);
    properties_panel_clear_selection();
    if (selected >= 0 && selected < scene_data_get_node_count()) scene_data_select_index(selected);
    g_applying = 0;
    g_cur = index;
    g_last_was_drag = 0;
    current_scene_set_dirty(g_cur != g_saved);
    return ok;
}

int scene_history_undo(void) {
    if (g_cur <= 0) return 0;
    return apply(g_cur - 1);
}

int scene_history_redo(void) {
    if (g_cur < 0 || g_cur >= g_count - 1) return 0;
    return apply(g_cur + 1);
}
