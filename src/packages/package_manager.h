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

#ifndef PACKAGE_MANAGER_H
#define PACKAGE_MANAGER_H

#define PKG_PLATFORM_COUNT 7
#define PKG_MAX_ARCHS 4

typedef enum {
    PKG_STATE_NOT_INSTALLED,
    PKG_STATE_PARTIAL,
    PKG_STATE_INSTALLED,
    PKG_STATE_UNAVAILABLE
} pkg_state_t;

typedef enum {
    PKG_MSG_NONE,
    PKG_MSG_INFO,
    PKG_MSG_WARNING,
    PKG_MSG_ERROR
} pkg_msg_kind_t;

typedef struct {
    int busy;
    pkg_msg_kind_t message_kind;
    char message[400];
    unsigned long long revision;
} pkg_status_t;

typedef enum {
    PKG_ROW_IDLE,
    PKG_ROW_QUEUED,
    PKG_ROW_ACTIVE,
    PKG_ROW_PAUSED
} pkg_row_kind_t;

typedef struct {
    pkg_row_kind_t kind;
    int percent;
    int extracting;
    int remove;
    int owned;
    unsigned long long bytes_done;
    unsigned long long bytes_total;
} pkg_row_t;

void package_manager_init(void);
void package_manager_shutdown(void);

const char *package_platform_name(int platform);
int package_platform_arch_count(int platform);
const char *package_arch_name(int platform, int arch);
int package_platform_has_archs(int platform);

const char *package_host_text(void);
pkg_state_t package_host_compiler_state(void);
int package_host_supported(void);

pkg_state_t package_arch_state(int platform, int arch);
pkg_state_t package_platform_state(int platform);

int package_install_arch(int platform, int arch);
int package_install_platform(int platform);
int package_install_host_compiler(void);
int package_run_arch(int platform);
pkg_state_t package_run_state(int platform);
int package_install_for_run(int platform);
int package_uninstall_arch(int platform, int arch);
int package_uninstall_platform(int platform);

void package_refresh_states(void);
unsigned long long package_states_revision(void);
void package_get_status(pkg_status_t *out);
int package_is_busy(void);
void package_row_status(int platform, int arch, pkg_row_t *out);
int package_row_pause(int platform, int arch);
int package_row_resume(int platform, int arch);
int package_row_cancel(int platform, int arch);

#endif
