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

#include <stdio.h>
#include <string.h>

#include "platform/common/window.h"
#include "editor/screens/project_center.h"
#include "editor/ui/kit.h"
#include "editor/dialogs/project.h"
#include "editor/dialogs/packages.h"
#include "editor/ui/loading_screen.h"
#include "editor/core/workspace.h"
#include "run/run_session.h"
#include "app/app_state.h"
#include "app/headless_commands.h"
#include "filesystem/rebax_paths.h"
#include "editor/dialogs/file_manager.h"
#include "packages/package_manager.h"
#include "editor/ui/dialog.h"
#include "editor/ui/windows.h"
#include "app/engine_settings.h"
#include "app/i18n.h"
#include "editor/screens/settings_page.h"
#include "editor/ui/theme.h"
#include "platform/android/storage.h"
#include "editor/core/exit_guard.h"

int main(int argc, char **argv) {
    int headless = headless_commands_run(argc, argv);
    if (headless >= 0) return headless;
    int start_w = 900, start_h = 560;
#if !defined(__ANDROID__)
    int saved_w = engine_settings_get_int("window_w", 0), saved_h = engine_settings_get_int("window_h", 0);
    if (saved_w >= 640 && saved_w <= 7680 && saved_h >= 400 && saved_h <= 4320) { start_w = saved_w; start_h = saved_h; }
#endif
    if (!window_init("Rebax Engine", start_w, start_h)) {
        return 1;
    }

    printf("Rebax_Engine started successfully.\n");

    window_set_ui_scale_percent(engine_settings_get()->ui_scale_percent);
    ui_theme_set_by_id(engine_settings_get()->theme);
    ui_theme_set_mode_by_id(engine_settings_get()->mode);
    i18n_init();

    android_storage_request_if_needed();
    file_manager_prewarm();

    int rebax_setup_needed = rebax_paths_is_setup_needed();
    if (rebax_setup_needed) {
        loading_screen_show_indefinite();
        rebax_paths_setup_start();
    }

    int packages_started = 0;
    while (!window_should_close()) {
        window_poll_events();
        ui_theme_update_system();
        exit_guard_update();

        if (rebax_setup_needed && !rebax_paths_setup_done()) {
            loading_screen_update();
            loading_screen_draw(window_get_width(), window_get_height());
            window_present();
            rebax_paths_setup_update();
            if (rebax_paths_setup_done()) {
                if (rebax_paths_setup_failed()) {
                    fprintf(stderr, "[rebax] WARNING: first-run setup failed - "
                                    "export won't work until this is resolved.\n");
                }
                loading_screen_hide();
            }
            continue;
        }

        if (!packages_started) {
            packages_started = 1;
            package_manager_init();
        }

        loading_screen_update();

        if (loading_screen_just_finished()) {
            app_state_set_screen(APP_SCREEN_EDITOR);
        }

        if (loading_screen_is_visible()) {
            loading_screen_draw(window_get_width(), window_get_height());
        } else if (app_state_get_screen() == APP_SCREEN_EDITOR) {
            run_session_update();
            if (ui_windows_any_open()) ui_windows_update(window_get_width(), window_get_height());
            else editor_workspace_update(window_get_width(), window_get_height());
            editor_workspace_poll();
            editor_workspace_draw(window_get_width(), window_get_height());
        } else if (app_state_get_screen() == APP_SCREEN_SETTINGS) {
            settings_page_update_and_draw(window_get_width(), window_get_height());
            if (settings_page_wants_close()) app_state_close_settings();
        } else {
            window_clear(UI_COLOR_BLACK_MUTED.r, UI_COLOR_BLACK_MUTED.g, UI_COLOR_BLACK_MUTED.b);
            project_center_draw(window_get_width(), window_get_height());
            if (ui_windows_any_open()) ui_windows_update(window_get_width(), window_get_height());
        }

        ui_windows_draw(window_get_width(), window_get_height());

        window_present();
    }

#if !defined(__ANDROID__)
    {
        int raw_w, raw_h;
        if (window_get_normal_size(&raw_w, &raw_h)) {
            int changed = engine_settings_put_int("window_w", raw_w);
            changed |= engine_settings_put_int("window_h", raw_h);
            if (changed) engine_settings_save();
        }
    }
#endif
    editor_workspace_shutdown();
    package_manager_shutdown();
    project_dialog_shutdown();
    packages_dialog_shutdown();
    project_center_shutdown();
    file_manager_shutdown();
    ui_kit_shutdown();
    ui_dialog_shutdown();
    i18n_shutdown();
    window_shutdown();
    return 0;
}
