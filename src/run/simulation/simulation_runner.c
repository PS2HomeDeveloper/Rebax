#include <string.h>
#include <stdio.h>

#include "run/simulation/simulation_runner.h"
#include "run/simulation/sim_profile.h"
#include "run/simulation/sim_clock.h"
#include "run/simulation/sim_input.h"
#include "run/simulation/sim_world.h"
#include "project/current_project.h"
#include "platform/common/window.h"
#include "editor/ui/kit.h"
#include "app/i18n.h"
#include "run/run_window.h"

static int g_running;
static int g_paused;
static float g_fps;
static double g_sim_time;
static int g_alternate_aspect;
#define SPEED_DEFAULT_INDEX 2
#define SPEED_COUNT 5
static int g_speed_index = SPEED_DEFAULT_INDEX;
static const double g_speeds[SPEED_COUNT] = { 0.25, 0.5, 1.0, 2.0, 4.0 };
static const char *g_speed_labels[SPEED_COUNT] = { "0.25x", "0.5x", "1x", "2x", "4x" };
static char g_error[256];
static sim_profile_t g_profile;
static sim_clock_t g_clock;
static sim_world_t *g_world;
static window_render_target_t *g_target;
static int g_target_width;
static int g_target_height;

static void set_error(const char *message) {
    snprintf(g_error, sizeof(g_error), "%s", message != NULL ? message : "");
}

static void target_destroy(void) {
    window_destroy_render_target(g_target);
    g_target = NULL;
    g_target_width = 0;
    g_target_height = 0;
}

static int target_create(void) {
    int width = g_profile.width;
    int height = g_profile.height;
    if (g_alternate_aspect && g_profile.alternate_width > 0 &&
        g_profile.alternate_height > 0) {
        width = g_profile.alternate_width;
        height = g_profile.alternate_height;
    }
    target_destroy();
    g_target = window_create_render_target(width, height, g_profile.nearest_filter);
    if (g_target == NULL) return 0;
    g_target_width = width;
    g_target_height = height;
    sim_world_set_origin(g_world, width / 2, height / 2);
    return 1;
}

static int rebuild(void) {
    if (!sim_world_build_from_scene(g_world)) {
        set_error("Simulation world could not be rebuilt");
        return 0;
    }
    sim_clock_init(&g_clock, g_profile.frame_rate);
    sim_clock_set_speed(&g_clock, g_speeds[g_speed_index]);
    g_paused = 0;
    g_sim_time = 0.0;
    return target_create();
}

static const run_window_source_t g_source;

int simulation_runner_start(void) {
    const project_settings_t *settings;
    project_type_t type;
    if (g_running) return 0;
    settings = current_project_get_settings();
    type = settings != NULL ? settings->type : PROJECT_TYPE_MODERN;
    sim_profile_load(&g_profile, type);
    g_world = sim_world_create();
    if (g_world == NULL) {
        set_error("Simulation could not start");
        return 0;
    }
    sim_world_set_limits(g_world, g_profile.texture_memory_mb,
                         g_profile.max_texture_size);
    if (!sim_world_build_from_scene(g_world) || !target_create()) {
        sim_world_destroy(g_world);
        g_world = NULL;
        target_destroy();
        set_error("Simulation world could not be created");
        return 0;
    }
    sim_input_set_profile(type == PROJECT_TYPE_PS1 || type == PROJECT_TYPE_PS2);
    sim_clock_init(&g_clock, g_profile.frame_rate);
    g_speed_index = SPEED_DEFAULT_INDEX;
    g_alternate_aspect = 0;
    g_paused = 0;
    g_sim_time = 0.0;
    g_running = 1;
    set_error("");
    run_window_open(&g_source);
    return 1;
}

void simulation_runner_stop(void) {
    run_window_close();
    target_destroy();
    sim_world_destroy(g_world);
    g_world = NULL;
    g_running = 0;
    g_paused = 0;
    g_sim_time = 0.0;
}

int simulation_runner_is_running(void) {
    return g_running;
}

const char *simulation_runner_error(void) {
    return g_error;
}

void simulation_runner_update(void) {
    int steps;
    int i;
    if (!g_running || g_world == NULL) return;
    sim_input_begin_frame();
    if (window_key_just_pressed_escape()) {
        simulation_runner_stop();
        return;
    }
    if (window_get_delta_time() > 0.0f) {
        g_fps = g_fps * 0.9f + (1.0f / window_get_delta_time()) * 0.1f;
    }
    steps = 0;
    sim_clock_update(&g_clock, window_get_delta_time(), &steps);
    for (i = 0; i < steps; i++) sim_world_update(g_world, (float)g_clock.step);
    g_sim_time += (double)steps * g_clock.step;
    if (sim_world_warning_count(g_world) > 0) {
        set_error(sim_world_warning(g_world));
    }
}

static void content_size(int *width, int *height) {
    *width = g_target_width;
    *height = g_target_height;
}

static int integer_scale(void) {
    return g_profile.integer_scale;
}

static int toolbar_fill(run_window_button_t *buttons) {
    static char speed_label[48];
    buttons[0].label = g_paused ? tr("Resume") : tr("Pause");
    buttons[0].enabled = 1;
    buttons[1].label = tr("Restart");
    buttons[1].enabled = 1;
    buttons[2].label = tr("Step");
    buttons[2].enabled = 1;
    buttons[3].label = tr("Aspect");
    buttons[3].enabled = g_profile.alternate_width > 0;
    snprintf(speed_label, sizeof(speed_label), "%s: %s", tr("Speed"), g_speed_labels[g_speed_index]);
    buttons[4].label = speed_label;
    buttons[4].enabled = 1;
    return 5;
}

static void button_clicked(int index) {
    if (index == 0) {
        g_paused = !g_paused;
        sim_clock_pause(&g_clock, g_paused);
    } else if (index == 1) {
        rebuild();
    } else if (index == 2) {
        if (!g_paused) {
            g_paused = 1;
            sim_clock_pause(&g_clock, 1);
        }
        sim_clock_step(&g_clock);
    } else if (index == 3) {
        g_alternate_aspect = !g_alternate_aspect;
        target_create();
    } else if (index == 4) {
        g_speed_index = (g_speed_index + 1) % SPEED_COUNT;
        sim_clock_set_speed(&g_clock, g_speeds[g_speed_index]);
    }
}

static const char *overlay_label(void) {
    static char line[256];
    snprintf(line, sizeof(line), "%s: %s  %dx%d  %s: %d  %d:%04.1f  %s %d", tr("Profile"), g_profile.label, g_target_width, g_target_height, tr("Nodes"),
             g_world != NULL ? sim_world_get_node_count(g_world) : 0, (int)(g_sim_time / 60.0), g_sim_time - 60.0 * (double)(int)(g_sim_time / 60.0),
             tr("Frame"), (int)(g_sim_time / g_clock.step + 0.5));
    if (sim_world_uses_default_camera(g_world)) {
        size_t used = strlen(line);
        snprintf(line + used, sizeof(line) - used, "  %s", tr("Default camera"));
    }
    return line;
}

static float overlay_fps(void) {
    return g_fps;
}

static void draw_content(const run_window_view_t *view) {
    if (!g_running || g_world == NULL || g_target == NULL) return;
    if (window_begin_render_target(g_target)) {
        window_clear(0, 0, 0);
        sim_world_draw(g_world);
        window_end_render_target();
    }
    window_draw_render_target(g_target, view->view_x, view->view_y, view->view_w, view->view_h, g_profile.nearest_filter);
}

static void draw_extra(const run_window_view_t *view) {
    if (!g_running || g_world == NULL) return;
    if (g_paused) {
        const char *text = tr("Paused");
        int tw = ui_kit_text_width(text, 11);
        window_fill_rect(view->panel_x + view->panel_w - tw - 28, view->panel_y + 8, tw + 20, 24, 0, 0, 0);
        ui_kit_text(text, 11, view->panel_x + view->panel_w - tw - 18, view->panel_y + 14, 255, 214, 120);
    }
    for (int i = 0; i < sim_world_warning_count(g_world) && i < 4; i++) {
        window_fill_rect(view->view_x + 8, view->view_y + view->view_h - 24 - i * 22, view->view_w - 16, 20, 92, 54, 28);
        ui_kit_text(tr(sim_world_warning_at(g_world, i)), 10, view->view_x + 14,
                    view->view_y + view->view_h - 20 - i * 22, 255, 232, 190);
    }
}

static const run_window_source_t g_source = {
    content_size, integer_scale, toolbar_fill, button_clicked, simulation_runner_stop,
    NULL, draw_content, draw_extra, overlay_label, overlay_fps
};
