/*
 *  ____  _____ ____    _    __  __
 * |  _ \| ____| __ )  / \   \ \/ /
 * | |_) | _| | _ \ / _ \   \  /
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

#include "run/compiled/game_process.h"

#include <stdio.h>
#include <string.h>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if defined(_WIN32)
#include <windows.h>

static HANDLE g_process;
static HANDLE g_pipe;
static char g_partial[1024];
static size_t g_partial_len;

int game_process_supported(void) { return 1; }

int game_process_start(const char *executable, const char *work_dir, char *error, size_t error_cap) {
    SECURITY_ATTRIBUTES attributes;
    HANDLE read_end = NULL, write_end = NULL;
    STARTUPINFOA startup;
    PROCESS_INFORMATION info;
    char command[2200];
    memset(&attributes, 0, sizeof(attributes));
    attributes.nLength = sizeof(attributes);
    attributes.bInheritHandle = TRUE;
    if (!CreatePipe(&read_end, &write_end, &attributes, 0)) {
        snprintf(error, error_cap, "Could not prepare the game output");
        return 0;
    }
    SetHandleInformation(read_end, HANDLE_FLAG_INHERIT, 0);
    memset(&startup, 0, sizeof(startup));
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdOutput = write_end;
    startup.hStdError = write_end;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    memset(&info, 0, sizeof(info));
    snprintf(command, sizeof(command), "\"%s\"", executable);
    if (!CreateProcessA(NULL, command, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, work_dir, &startup, &info)) {
        CloseHandle(read_end);
        CloseHandle(write_end);
        snprintf(error, error_cap, "Could not start the game");
        return 0;
    }
    CloseHandle(write_end);
    CloseHandle(info.hThread);
    g_process = info.hProcess;
    g_pipe = read_end;
    g_partial_len = 0;
    return 1;
}

int game_process_read_line(char *line, size_t cap) {
    if (g_pipe == NULL) return 0;
    for (;;) {
        DWORD available = 0, got = 0;
        char c;
        if (!PeekNamedPipe(g_pipe, NULL, 0, NULL, &available, NULL) || available == 0) {
            if (g_process == NULL || WaitForSingleObject(g_process, 0) == WAIT_OBJECT_0) {
                if (g_partial_len > 0) {
                    g_partial[g_partial_len] = '\0';
                    snprintf(line, cap, "%s", g_partial);
                    g_partial_len = 0;
                    return 1;
                }
            }
            return 0;
        }
        if (!ReadFile(g_pipe, &c, 1, &got, NULL) || got == 0) return 0;
        if (c == '\n') {
            g_partial[g_partial_len] = '\0';
            snprintf(line, cap, "%s", g_partial);
            g_partial_len = 0;
            return 1;
        }
        if (c != '\r' && g_partial_len < sizeof(g_partial) - 1) g_partial[g_partial_len++] = c;
    }
}

int game_process_alive(int *exit_code) {
    DWORD code = 0;
    if (g_process == NULL) return 0;
    if (WaitForSingleObject(g_process, 0) == WAIT_TIMEOUT) return 1;
    GetExitCodeProcess(g_process, &code);
    if (exit_code) *exit_code = (int)code;
    return 0;
}

void game_process_kill(void) {
    if (g_process != NULL) {
        if (WaitForSingleObject(g_process, 0) == WAIT_TIMEOUT) TerminateProcess(g_process, 1);
        CloseHandle(g_process);
        g_process = NULL;
    }
    if (g_pipe != NULL) {
        CloseHandle(g_pipe);
        g_pipe = NULL;
    }
    g_partial_len = 0;
}

#elif defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE

int game_process_supported(void) { return 0; }
int game_process_start(const char *executable, const char *work_dir, char *error, size_t error_cap) {
    (void)executable;
    (void)work_dir;
    snprintf(error, error_cap, "Running games is not available on this device");
    return 0;
}
int game_process_read_line(char *line, size_t cap) { (void)line; (void)cap; return 0; }
int game_process_alive(int *exit_code) { (void)exit_code; return 0; }
void game_process_kill(void) {}

#else
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static pid_t g_pid = -1;
static int g_fd = -1;
static int g_status;
static int g_reaped;
static char g_partial[1024];
static size_t g_partial_len;

int game_process_supported(void) { return 1; }

int game_process_start(const char *executable, const char *work_dir, char *error, size_t error_cap) {
    int fds[2];
    if (pipe(fds) != 0) {
        snprintf(error, error_cap, "Could not prepare the game output");
        return 0;
    }
    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        snprintf(error, error_cap, "Could not start the game");
        return 0;
    }
    if (pid == 0) {
        setpgid(0, 0);
        dup2(fds[1], 1);
        dup2(fds[1], 2);
        close(fds[0]);
        close(fds[1]);
        if (work_dir != NULL && work_dir[0] != '\0' && chdir(work_dir) != 0) _exit(126);
        execl(executable, executable, (char *)NULL);
        _exit(127);
    }
    setpgid(pid, pid);
    close(fds[1]);
    fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL, 0) | O_NONBLOCK);
    g_pid = pid;
    g_fd = fds[0];
    g_status = 0;
    g_reaped = 0;
    g_partial_len = 0;
    return 1;
}

int game_process_read_line(char *line, size_t cap) {
    if (g_fd < 0) return 0;
    for (;;) {
        char c;
        ssize_t n = read(g_fd, &c, 1);
        if (n == 1) {
            if (c == '\n') {
                g_partial[g_partial_len] = '\0';
                snprintf(line, cap, "%s", g_partial);
                g_partial_len = 0;
                return 1;
            }
            if (c != '\r' && g_partial_len < sizeof(g_partial) - 1) g_partial[g_partial_len++] = c;
            continue;
        }
        if (n == 0 && g_partial_len > 0) {
            g_partial[g_partial_len] = '\0';
            snprintf(line, cap, "%s", g_partial);
            g_partial_len = 0;
            return 1;
        }
        return 0;
    }
}

int game_process_alive(int *exit_code) {
    if (g_pid < 0) return 0;
    if (!g_reaped) {
        int status = 0;
        pid_t done = waitpid(g_pid, &status, WNOHANG);
        if (done == 0) return 1;
        g_reaped = 1;
        g_status = status;
    }
    if (exit_code) *exit_code = WIFEXITED(g_status) ? WEXITSTATUS(g_status) : 128 + (WIFSIGNALED(g_status) ? WTERMSIG(g_status) : 0);
    return 0;
}

void game_process_kill(void) {
    if (g_pid >= 0) {
        if (!g_reaped) {
            int status = 0;
            kill(-g_pid, SIGKILL);
            kill(g_pid, SIGKILL);
            waitpid(g_pid, &status, 0);
        }
        g_pid = -1;
    }
    if (g_fd >= 0) {
        close(g_fd);
        g_fd = -1;
    }
    g_partial_len = 0;
}
#endif
