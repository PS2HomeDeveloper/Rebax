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

#define _POSIX_C_SOURCE 200809L

#include "app/i18n.h"
#include "packages/package_manager.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <dirent.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <SDL.h>

#include "network/https_client.h"
#include "network/package_fetch.h"
#include "filesystem/rebax_fs.h"
#include "filesystem/rebax_paths.h"
#include "filesystem/resource_file.h"
#include "packages/package_version.h"

#define TOOLCHAINS_URL "https://github.com/PS2HomeDeveloper/Rebax-Toolchains/releases/latest/download"
#define REBAX_STR2(x) #x
#define REBAX_STR(x) REBAX_STR2(x)
#define SDKS_URL "https://github.com/PS2HomeDeveloper/Rebax-SDKs/releases/download/v" REBAX_STR(REBAX_ENGINE_VERSION)
#define PATH_CAP 1536

typedef enum { KIND_CLANG, KIND_GCC_PS1, KIND_GCC_PS2, KIND_SDK } kind_t;

typedef struct {
    const char *name;
    int arch_count;
    const char *arch[PKG_MAX_ARCHS];
    const char *sdk[PKG_MAX_ARCHS];
    int modern;
} platform_def_t;

static const platform_def_t PLATFORMS[PKG_PLATFORM_COUNT] = {
    { "Android", 4, { "arm64-v8a", "armeabi-v7a", "x86", "x86_64" },
      { "android-arm64-v8a", "android-armeabi-v7a", "android-x86", "android-x86_64" }, 1 },
    { "Linux", 4, { "arm64", "arm", "x86", "x86_64" },
      { "linux-arm64", "linux-arm", "linux-x86", "linux-x86_64" }, 1 },
    { "Windows", 4, { "arm64", "arm", "x86", "x86_64" },
      { "windows-arm64", "windows-arm", "windows-x86", "windows-x86_64" }, 1 },
    { "macOS", 2, { "arm64", "x86_64" }, { "macos-arm64", "macos-x86_64" }, 1 },
    { "iOS", 2, { "arm64 (device)", "x86_64 (simulator)" }, { "ios-arm64", "ios-simulator-x86_64" }, 1 },
    { "PlayStation 2", 0, { NULL }, { "ps2" }, 0 },
    { "PlayStation 1", 0, { NULL }, { "ps1" }, 0 }
};

typedef struct {
    int install;
    kind_t kind;
    char file[160];
    char label[160];
    char dest_parent[PATH_CAP];
    char dest_name[64];
    int arch;
} job_t;

static SDL_mutex *g_lock;
static int g_ready;
static volatile int g_shutdown;
static volatile int g_refresh_pending;

#define MAX_REQ 16
#define MAX_REQ_JOBS 12
#define MAX_WORKERS 3

typedef struct {
    int id;
    int platform;
    int arch;
    int remove;
    int paused;
    int cancelled;
    int failed;
    int job_count;
    int sizes_state;
    int bytes_ok;
    unsigned char jstate[MAX_REQ_JOBS];
    unsigned char jextr[MAX_REQ_JOBS];
    unsigned char jpct[MAX_REQ_JOBS];
    unsigned long long size[MAX_REQ_JOBS];
    job_t jobs[MAX_REQ_JOBS];
} req_t;

typedef struct {
    SDL_Thread *thread;
    volatile int running;
    volatile int cancel;
    int req_id;
    int job;
    char dest[PATH_CAP];
} slot_t;

static slot_t g_slots[MAX_WORKERS];
static int g_worker_limit = 1;

static req_t g_reqs[MAX_REQ];
static int g_req_count;
static int g_next_id = 1;
static pkg_msg_kind_t g_msg_kind;
static char g_msg[400];
static unsigned long long g_status_rev;
static unsigned long long g_states_rev;

static char g_host_platform[16];
static char g_host_arch[16];
static char g_host_text[64];
static int g_host_supported;

static pkg_state_t g_arch_state[PKG_PLATFORM_COUNT][PKG_MAX_ARCHS];
static pkg_state_t g_host_clang_state;

static void detect_host(void) {
#if defined(__ANDROID__)
    snprintf(g_host_platform, sizeof(g_host_platform), "android");
#elif defined(_WIN32)
    snprintf(g_host_platform, sizeof(g_host_platform), "windows");
#elif defined(__APPLE__)
#if TARGET_OS_IPHONE
    snprintf(g_host_platform, sizeof(g_host_platform), "ios");
#else
    snprintf(g_host_platform, sizeof(g_host_platform), "macos");
#endif
#else
    snprintf(g_host_platform, sizeof(g_host_platform), "linux");
#endif
#if defined(__x86_64__) || defined(_M_X64)
    snprintf(g_host_arch, sizeof(g_host_arch), "x86_64");
#elif defined(__aarch64__) || defined(_M_ARM64)
    snprintf(g_host_arch, sizeof(g_host_arch), "%s", strcmp(g_host_platform, "android") == 0 ? "arm64-v8a" : "arm64");
#elif defined(__i386__) || defined(_M_IX86)
    snprintf(g_host_arch, sizeof(g_host_arch), "x86");
#elif defined(__arm__) || defined(_M_ARM)
    snprintf(g_host_arch, sizeof(g_host_arch), "%s", strcmp(g_host_platform, "android") == 0 ? "armeabi-v7a" : "arm");
#else
    snprintf(g_host_arch, sizeof(g_host_arch), "x86_64");
#endif
    snprintf(g_host_text, sizeof(g_host_text), "%s-%s", g_host_platform, g_host_arch);
    g_host_supported = strcmp(g_host_platform, "ios") != 0;
}

static int dir_has_children(const char *dir, const char *const *names) {
    char path[PATH_CAP];
    if (!rebax_fs_is_dir(dir)) return 0;
    for (int i = 0; names[i]; i++) {
        snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
        if (!rebax_fs_is_dir(path)) return 0;
    }
    return 1;
}

static int dir_not_empty(const char *dir) {
    if (!rebax_fs_is_dir(dir)) return 0;
    DIR *d = opendir(dir);
    if (!d) return 0;
    int found = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0) { found = 1; break; }
    }
    closedir(d);
    return found;
}

static int component_ok(kind_t kind, const char *dir) {
    static const char *const clang[] = { "bin", NULL };
    if (kind == KIND_CLANG) return dir_has_children(dir, clang);
    return dir_not_empty(dir);
}

static int sdk_ok(int platform, int arch) {
    static const char *const modern[] = { "standard", "runtime", "graphics", NULL };
    static const char *const console[] = { "standard", "graphics", NULL };
    char dir[PATH_CAP];
    const platform_def_t *p = &PLATFORMS[platform];
    snprintf(dir, sizeof(dir), "%s/%s", rebax_sdks_dir(), p->sdk[arch]);
    return dir_has_children(dir, p->modern ? modern : console);
}

static void gcc_dir_for(int platform, char *out, size_t cap) {
    snprintf(out, cap, "%s/%s", rebax_toolchains_dir(), platform == 5 ? "gcc-ps2" : "gcc-ps1");
}

static int host_clang_ok(void) {
    char dir[PATH_CAP];
    snprintf(dir, sizeof(dir), "%s/clang", rebax_toolchains_dir());
    return component_ok(KIND_CLANG, dir);
}

static int gcc_ok(int platform) {
    char dir[PATH_CAP];
    gcc_dir_for(platform, dir, sizeof(dir));
    return component_ok(platform == 5 ? KIND_GCC_PS2 : KIND_GCC_PS1, dir);
}

void package_refresh_states(void) {
    int clang = host_clang_ok();
    g_host_clang_state = !g_host_supported ? PKG_STATE_UNAVAILABLE : (clang ? PKG_STATE_INSTALLED : PKG_STATE_NOT_INSTALLED);
    for (int p = 0; p < PKG_PLATFORM_COUNT; p++) {
        int count = PLATFORMS[p].arch_count ? PLATFORMS[p].arch_count : 1;
        for (int a = 0; a < count; a++) {
            pkg_state_t s;
            if (!g_host_supported) s = PKG_STATE_UNAVAILABLE;
            else {
                int sdk = sdk_ok(p, a);
                int compiler = p >= 5 ? gcc_ok(p) : clang;
                s = (sdk && compiler) ? PKG_STATE_INSTALLED : (sdk || compiler ? PKG_STATE_PARTIAL : PKG_STATE_NOT_INSTALLED);
            }
            g_arch_state[p][a] = s;
        }
    }
    g_states_rev++;
}

static void set_message(pkg_msg_kind_t kind, const char *text) {
    SDL_LockMutex(g_lock);
    g_msg_kind = kind;
    snprintf(g_msg, sizeof(g_msg), "%s", text ? text : "");
    g_status_rev++;
    SDL_UnlockMutex(g_lock);
}

static req_t *find_req(int id) {
    for (int i = 0; i < g_req_count; i++) if (g_reqs[i].id == id) return &g_reqs[i];
    return NULL;
}

static void remove_req(req_t *r) {
    int i = (int)(r - g_reqs);
    for (; i < g_req_count - 1; i++) g_reqs[i] = g_reqs[i + 1];
    g_req_count--;
}

static void set_progress(slot_t *slot, int extracting, unsigned long long done, unsigned long long total) {
    int pct = total ? (int)(done * 100 / total) : 0;
    int v = extracting ? 85 + pct * 15 / 100 : pct * 85 / 100;
    SDL_LockMutex(g_lock);
    req_t *r = find_req(slot->req_id);
    if (r != NULL && slot->job >= 0 && slot->job < r->job_count) {
        r->jextr[slot->job] = (unsigned char)extracting;
        if (v > r->jpct[slot->job]) { r->jpct[slot->job] = (unsigned char)v; g_status_rev++; }
    }
    SDL_UnlockMutex(g_lock);
}

static void on_download(unsigned long long done, unsigned long long total, void *user) {
    set_progress((slot_t *)user, 0, done, total);
}

static void on_extract(unsigned long long done, unsigned long long total, void *user) {
    set_progress((slot_t *)user, 1, done, total);
}

static void on_warning(const char *text, void *user) {
    (void)user;
    set_message(PKG_MSG_WARNING, text);
}

static void downloads_dir(char *out, size_t cap) {
    snprintf(out, cap, "%s/Downloads", rebax_temp_dir());
}

static void queue_file(char *out, size_t cap) {
    char dir[PATH_CAP];
    downloads_dir(dir, sizeof(dir));
    snprintf(out, cap, "%s/queue.cfg", dir);
}

static void save_queue(void) {
    char dir[PATH_CAP], path[PATH_CAP];
    downloads_dir(dir, sizeof(dir));
    queue_file(path, sizeof(path));
    SDL_LockMutex(g_lock);
    int any = 0;
    for (int i = 0; i < g_req_count; i++) if (!g_reqs[i].remove) any = 1;
    FILE *f = NULL;
    if (any && rebax_fs_mkdir_p(dir)) f = fopen(path, "w");
    if (f == NULL) {
        if (!any) remove(path);
        SDL_UnlockMutex(g_lock);
        return;
    }
    for (int i = 0; i < g_req_count; i++) {
        const req_t *r = &g_reqs[i];
        if (r->remove) continue;
        fprintf(f, "R\t%d\t%d\t%d\t%d\n", r->platform, r->arch, 0, 0);
        for (int k = 0; k < r->job_count; k++) {
            const job_t *j = &r->jobs[k];
            fprintf(f, "J\t%d\t%d\t%s\t%s\t%s\t%s\n", (int)j->kind, j->arch, j->file, j->label, j->dest_parent, j->dest_name);
        }
    }
    fclose(f);
    SDL_UnlockMutex(g_lock);
}

static void discard_partials(const req_t *r) {
    char dir[PATH_CAP], part[PATH_CAP];
    downloads_dir(dir, sizeof(dir));
    for (int i = 0; i < r->job_count; i++) {
        if (!r->jobs[i].install) continue;
        snprintf(part, sizeof(part), "%s/%s.part", dir, r->jobs[i].file);
        remove(part);
    }
}

static int normalise_into(const char *tmp, const char *dest) {
    int entries = 0;
    DIR *d = opendir(tmp);
    if (!d) return 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        entries++;
    }
    closedir(d);
    if (entries == 0) return 0;
    return rebax_fs_move(tmp, dest);
}

static int run_install(const job_t *j, slot_t *slot, char *err, size_t cap) {
    char dest[PATH_CAP], tmp[PATH_CAP], work[PATH_CAP];
    snprintf(dest, sizeof(dest), "%s/%s", j->dest_parent, j->dest_name);
    snprintf(tmp, sizeof(tmp), "%s/.rebax-tmp-%s", j->dest_parent, j->dest_name);
    downloads_dir(work, sizeof(work));
    rebax_fs_remove_recursive(dest);
    rebax_fs_remove_recursive(tmp);
    if (!rebax_fs_mkdir_p(tmp)) { snprintf(err, cap, "cannot create %s", tmp); return 0; }
    rebax_fetch_hooks_t hooks;
    memset(&hooks, 0, sizeof(hooks));
    hooks.on_download = on_download;
    hooks.on_extract = on_extract;
    hooks.on_warning = on_warning;
    hooks.cancel = &slot->cancel;
    hooks.user = slot;
    const char *base = j->kind == KIND_SDK ? SDKS_URL : TOOLCHAINS_URL;
    if (!rebax_package_fetch(base, j->file, work, tmp, &hooks, err, cap)) {
        rebax_fs_remove_recursive(tmp);
        return 0;
    }
    if (!normalise_into(tmp, dest)) {
        rebax_fs_remove_recursive(tmp);
        rebax_fs_remove_recursive(dest);
        snprintf(err, cap, tr("the package %s is empty or damaged"), j->file);
        return 0;
    }
    if (!component_ok(j->kind, dest)) {
        rebax_fs_remove_recursive(dest);
        snprintf(err, cap, tr("the package %s does not have the expected folders"), j->file);
        return 0;
    }
    if (j->kind == KIND_SDK) package_version_write(dest);
    return 1;
}

static void fetch_sizes(int id, slot_t *slot) {
    char work[PATH_CAP];
    const char *files[MAX_REQ_JOBS];
    int idx[MAX_REQ_JOBS];
    char names[MAX_REQ_JOBS][160];
    int kinds[MAX_REQ_JOBS];
    unsigned long long sizes[MAX_REQ_JOBS];
    unsigned long long out[MAX_REQ_JOBS];
    int count = 0, need = 0, got = 0;
    memset(out, 0, sizeof(out));
    SDL_LockMutex(g_lock);
    req_t *r = find_req(id);
    if (r == NULL || r->remove || r->sizes_state != 0) { SDL_UnlockMutex(g_lock); return; }
    r->sizes_state = 1;
    for (int k = 0; k < r->job_count; k++) {
        char dest[PATH_CAP];
        const job_t *j = &r->jobs[k];
        snprintf(dest, sizeof(dest), "%s/%s", j->dest_parent, j->dest_name);
        if (!j->install || component_ok(j->kind, dest)) continue;
        snprintf(names[count], sizeof(names[count]), "%s", j->file);
        kinds[count] = j->kind == KIND_SDK;
        idx[count] = k;
        count++;
    }
    SDL_UnlockMutex(g_lock);
    if (count == 0) goto finish;
    downloads_dir(work, sizeof(work));
    for (int sdk = 0; sdk < 2; sdk++) {
        int n = 0, map[MAX_REQ_JOBS];
        for (int i = 0; i < count; i++) if (kinds[i] == sdk) { files[n] = names[i]; map[n] = i; n++; }
        if (n == 0) continue;
        need += n;
        rebax_package_sizes(sdk ? SDKS_URL : TOOLCHAINS_URL, work, files, n, sizes, &slot->cancel);
        for (int i = 0; i < n; i++) if (sizes[i] > 0) { out[idx[map[i]]] = sizes[i]; got++; }
    }
finish:
    SDL_LockMutex(g_lock);
    r = find_req(id);
    if (r != NULL) {
        r->sizes_state = slot->cancel ? 0 : 2;
        if (need > 0 && got == need) {
            for (int k = 0; k < r->job_count; k++) r->size[k] = out[k];
            r->bytes_ok = 1;
        }
        g_status_rev++;
    }
    SDL_UnlockMutex(g_lock);
}

static int running_count(const req_t *r) {
    int n = 0;
    for (int k = 0; k < r->job_count; k++) if (r->jstate[k] == 1) n++;
    return n;
}

static int done_count(const req_t *r) {
    int n = 0;
    for (int k = 0; k < r->job_count; k++) if (r->jstate[k] == 2) n++;
    return n;
}

static void cancel_slots(int req_id, int only_downloading) {
    for (int i = 0; i < MAX_WORKERS; i++) {
        slot_t *s = &g_slots[i];
        if (!s->running || s->req_id != req_id) continue;
        if (only_downloading) {
            const req_t *r = find_req(req_id);
            if (r != NULL && s->job >= 0 && s->job < r->job_count && r->jextr[s->job]) continue;
        }
        s->cancel = 1;
    }
}

static int dest_busy(const slot_t *self, const job_t *j) {
    char dest[PATH_CAP];
    snprintf(dest, sizeof(dest), "%s/%s", j->dest_parent, j->dest_name);
    for (int i = 0; i < MAX_WORKERS; i++) {
        const slot_t *s = &g_slots[i];
        if (s != self && s->running && s->dest[0] && strcmp(s->dest, dest) == 0) return 1;
    }
    return 0;
}

static void finish_request(req_t *r) {
    if (running_count(r) > 0) return;
    if (r->cancelled) {
        discard_partials(r);
        remove_req(r);
        g_msg_kind = PKG_MSG_INFO;
        snprintf(g_msg, sizeof(g_msg), "Cancelled.");
    } else if (r->failed || done_count(r) >= r->job_count) {
        remove_req(r);
    }
    g_status_rev++;
}

static int worker(void *arg) {
    slot_t *slot = (slot_t *)arg;
    for (;;) {
        char err[400];
        SDL_LockMutex(g_lock);
        req_t *r = NULL;
        int k = -1;
        if (!g_shutdown) {
            for (int i = 0; i < g_req_count && r == NULL; i++) {
                req_t *c = &g_reqs[i];
                if (c->paused || c->cancelled || c->failed) continue;
                for (int j = 0; j < c->job_count; j++) {
                    if (c->jstate[j] != 0 || dest_busy(slot, &c->jobs[j])) continue;
                    r = c;
                    k = j;
                    break;
                }
            }
        }
        if (r == NULL) {
            slot->dest[0] = '\0';
            slot->running = 0;
            SDL_UnlockMutex(g_lock);
            return 0;
        }
        int id = r->id;
        job_t j = r->jobs[k];
        r->jstate[k] = 1;
        r->jpct[k] = 0;
        r->jextr[k] = 0;
        slot->req_id = id;
        slot->job = k;
        slot->cancel = 0;
        snprintf(slot->dest, sizeof(slot->dest), "%s/%s", j.dest_parent, j.dest_name);
        SDL_UnlockMutex(g_lock);

        fetch_sizes(id, slot);

        int ok = 1;
        err[0] = '\0';
        if (j.install) {
            if (!component_ok(j.kind, slot->dest)) ok = run_install(&j, slot, err, sizeof(err));
        } else if (!rebax_fs_remove_recursive(slot->dest)) {
            snprintf(err, sizeof(err), "cannot remove %s", j.label);
            ok = 0;
        }

        SDL_LockMutex(g_lock);
        r = find_req(id);
        if (r != NULL) {
            if (ok) {
                r->jstate[k] = 2;
                r->jpct[k] = 100;
                r->jextr[k] = 0;
                g_refresh_pending = 1;
            } else {
                r->jstate[k] = 0;
                r->jextr[k] = 0;
                if (!g_shutdown && !slot->cancel) {
                    g_msg_kind = PKG_MSG_ERROR;
                    snprintf(g_msg, sizeof(g_msg), "%s", err);
                    r->failed = 1;
                    cancel_slots(id, 0);
                }
            }
            g_status_rev++;
            finish_request(r);
        }
        slot->dest[0] = '\0';
        g_refresh_pending = 1;
        SDL_UnlockMutex(g_lock);
        save_queue();
    }
}

static void ensure_worker(void) {
    for (int i = 0; i < g_worker_limit; i++) {
        slot_t *s = &g_slots[i];
        SDL_LockMutex(g_lock);
        int busy = s->running;
        SDL_UnlockMutex(g_lock);
        if (busy) continue;
        if (s->thread) { SDL_WaitThread(s->thread, NULL); s->thread = NULL; }
        SDL_LockMutex(g_lock);
        s->running = 1;
        s->cancel = 0;
        SDL_UnlockMutex(g_lock);
        s->thread = SDL_CreateThread(worker, "rebax-packages", s);
        if (!s->thread) {
            SDL_LockMutex(g_lock);
            s->running = 0;
            SDL_UnlockMutex(g_lock);
            set_message(PKG_MSG_ERROR, "cannot start the download thread");
            return;
        }
    }
}

static req_t *new_req(int platform, int arch, int remove_flag) {
    if (g_req_count >= MAX_REQ) return NULL;
    for (int i = 0; i < g_req_count; i++) {
        if (g_reqs[i].platform == platform && g_reqs[i].arch == arch) return NULL;
    }
    req_t *r = &g_reqs[g_req_count++];
    memset(r, 0, sizeof(*r));
    r->id = g_next_id++;
    r->platform = platform;
    r->arch = arch;
    r->remove = remove_flag;
    return r;
}

static int add_job(req_t *r, int install, kind_t kind, const char *file, const char *label, const char *parent, const char *name, int arch) {
    for (int i = 0; i < r->job_count; i++) {
        if (r->jobs[i].install == install && strcmp(r->jobs[i].dest_name, name) == 0 && strcmp(r->jobs[i].dest_parent, parent) == 0) return 1;
    }
    if (r->job_count >= MAX_REQ_JOBS) return 0;
    job_t *j = &r->jobs[r->job_count++];
    j->install = install;
    j->kind = kind;
    j->arch = arch;
    snprintf(j->file, sizeof(j->file), "%s", file);
    snprintf(j->label, sizeof(j->label), "%s", label);
    snprintf(j->dest_parent, sizeof(j->dest_parent), "%s", parent);
    snprintf(j->dest_name, sizeof(j->dest_name), "%s", name);
    return 1;
}

static void queue_host_clang(req_t *r) {
    char file[160], parent[PATH_CAP];
    if (host_clang_ok()) return;
    snprintf(file, sizeof(file), "rebax-clang-%s.tar.xz", g_host_text);
    snprintf(parent, sizeof(parent), "%s", rebax_toolchains_dir());
    add_job(r, 1, KIND_CLANG, file, "the build tools", parent, "clang", -1);
}

static void queue_arch(req_t *r, int p, int a) {
    char file[160], label[160], parent[PATH_CAP];
    const platform_def_t *pd = &PLATFORMS[p];
    if (p >= 5) {
        if (!gcc_ok(p)) {
            snprintf(file, sizeof(file), "rebax-gcc-%s-%s.tar.xz", p == 5 ? "ps2" : "ps1", g_host_text);
            snprintf(label, sizeof(label), "%s compiler (gcc)", pd->name);
            snprintf(parent, sizeof(parent), "%s", rebax_toolchains_dir());
            add_job(r, 1, p == 5 ? KIND_GCC_PS2 : KIND_GCC_PS1, file, label, parent, p == 5 ? "gcc-ps2" : "gcc-ps1", -1);
        }
    } else {
        queue_host_clang(r);
    }
    if (!sdk_ok(p, a)) {
        snprintf(file, sizeof(file), "rebax-sdk-%s.tar.xz", pd->sdk[a]);
        snprintf(label, sizeof(label), "%s SDK%s%s", pd->name, pd->arch_count ? " " : "", pd->arch_count ? pd->arch[a] : "");
        snprintf(parent, sizeof(parent), "%s", rebax_sdks_dir());
        add_job(r, 1, KIND_SDK, file, label, parent, pd->sdk[a], a);
    }
}

static void queue_remove_arch(req_t *r, int p, int a) {
    char label[160], parent[PATH_CAP];
    const platform_def_t *pd = &PLATFORMS[p];
    snprintf(label, sizeof(label), "%s%s%s", pd->name, pd->arch_count ? " " : "", pd->arch_count ? pd->arch[a] : "");
    snprintf(parent, sizeof(parent), "%s", rebax_sdks_dir());
    add_job(r, 0, KIND_SDK, "", label, parent, pd->sdk[a], a);
    if (p >= 5) {
        char gparent[PATH_CAP];
        snprintf(gparent, sizeof(gparent), "%s", rebax_toolchains_dir());
        add_job(r, 0, p == 5 ? KIND_GCC_PS2 : KIND_GCC_PS1, "", "the gcc compiler", gparent, p == 5 ? "gcc-ps2" : "gcc-ps1", -1);
    }
}

static int start_req(int platform, int owner_arch, int remove_flag) {
    if (!g_ready || !g_host_supported) return 0;
    SDL_LockMutex(g_lock);
    req_t *r = new_req(platform, owner_arch, remove_flag);
    if (r == NULL) { SDL_UnlockMutex(g_lock); return 0; }
    if (platform < 0) {
        queue_host_clang(r);
    } else {
        int count = PLATFORMS[platform].arch_count ? PLATFORMS[platform].arch_count : 1;
        int from = owner_arch < 0 ? 0 : owner_arch;
        int to = owner_arch < 0 ? count : owner_arch + 1;
        for (int a = from; a < to; a++) {
            if (remove_flag) queue_remove_arch(r, platform, a);
            else queue_arch(r, platform, a);
        }
    }
    if (r->job_count == 0) {
        remove_req(r);
        SDL_UnlockMutex(g_lock);
        return 0;
    }
    g_msg_kind = PKG_MSG_NONE;
    g_msg[0] = '\0';
    g_status_rev++;
    SDL_UnlockMutex(g_lock);
    save_queue();
    ensure_worker();
    return 1;
}

int package_run_arch(int platform) {
    if (platform < 0 || platform >= PKG_PLATFORM_COUNT) return -1;
    if (PLATFORMS[platform].arch_count == 0) return 0;
    const char *name = PLATFORMS[platform].name;
    size_t n = strlen(g_host_platform);
    if (strlen(name) != n) return -1;
    for (size_t i = 0; i < n; i++) {
        char c = name[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (c != g_host_platform[i]) return -1;
    }
    for (int a = 0; a < PLATFORMS[platform].arch_count; a++) if (strcmp(PLATFORMS[platform].arch[a], g_host_arch) == 0) return a;
    return -1;
}

pkg_state_t package_run_state(int platform) {
    int a = package_run_arch(platform);
    if (!g_host_supported) return PKG_STATE_UNAVAILABLE;
    if (a < 0) return PKG_STATE_UNAVAILABLE;
    return g_arch_state[platform][a];
}

int package_install_for_run(int platform) {
    int a = package_run_arch(platform);
    if (a < 0) return 0;
    return start_req(platform, a, 0);
}

int package_install_arch(int p, int a) { return start_req(p, a, 0); }
int package_install_platform(int p) { return start_req(p, -1, 0); }
int package_install_host_compiler(void) { return start_req(-1, -1, 0); }
int package_uninstall_arch(int p, int a) { return start_req(p, a, 1); }
int package_uninstall_platform(int p) { return start_req(p, -1, 1); }

static req_t *find_row_req(int platform, int arch) {
    for (int i = 0; i < g_req_count; i++) {
        if (g_reqs[i].platform == platform && g_reqs[i].arch == arch) return &g_reqs[i];
    }
    return NULL;
}

int package_row_pause(int platform, int arch) {
    int ok = 0;
    if (!g_ready) return 0;
    SDL_LockMutex(g_lock);
    req_t *r = find_row_req(platform, arch);
    if (r != NULL && !r->remove && !r->paused) {
        int running = running_count(r), extracting = 0;
        for (int k = 0; k < r->job_count; k++) if (r->jstate[k] == 1 && r->jextr[k]) extracting++;
        if (!(running > 0 && extracting == running)) {
            r->paused = 1;
            cancel_slots(r->id, 1);
            g_status_rev++;
            ok = 1;
        }
    }
    SDL_UnlockMutex(g_lock);
    if (ok) save_queue();
    return ok;
}

int package_row_resume(int platform, int arch) {
    int ok = 0;
    if (!g_ready) return 0;
    SDL_LockMutex(g_lock);
    req_t *r = find_row_req(platform, arch);
    if (r != NULL && r->paused) {
        r->paused = 0;
        g_status_rev++;
        ok = 1;
    }
    SDL_UnlockMutex(g_lock);
    if (ok) ensure_worker();
    return ok;
}

int package_row_cancel(int platform, int arch) {
    int ok = 0;
    if (!g_ready) return 0;
    SDL_LockMutex(g_lock);
    req_t *r = find_row_req(platform, arch);
    if (r != NULL) {
        r->cancelled = 1;
        cancel_slots(r->id, 0);
        finish_request(r);
        g_status_rev++;
        ok = 1;
    }
    SDL_UnlockMutex(g_lock);
    if (ok) save_queue();
    return ok;
}

static void row_bytes(const req_t *r, unsigned long long *done, unsigned long long *total) {
    unsigned long long t = 0, d = 0;
    *done = *total = 0;
    if (!r->bytes_ok || r->remove) return;
    for (int k = 0; k < r->job_count; k++) {
        t += r->size[k];
        d += r->jstate[k] == 2 ? r->size[k] : r->size[k] * (unsigned long long)r->jpct[k] / 100ull;
    }
    if (d > t) d = t;
    *done = d;
    *total = t;
}

static void fill_row(const req_t *r, pkg_row_t *o) {
    unsigned long long d, t;
    int running = running_count(r), extracting = 0, sum = 0;
    for (int k = 0; k < r->job_count; k++) {
        sum += r->jstate[k] == 2 ? 100 : r->jpct[k];
        if (r->jstate[k] == 1 && r->jextr[k]) extracting++;
    }
    o->kind = r->paused ? PKG_ROW_PAUSED : (running > 0 ? PKG_ROW_ACTIVE : PKG_ROW_QUEUED);
    o->percent = r->job_count > 0 ? sum / r->job_count : 0;
    row_bytes(r, &d, &t);
    o->bytes_done = d;
    o->bytes_total = t;
    if (t > 0) o->percent = (int)(d * 100ull / t);
    o->extracting = running > 0 && extracting == running;
    o->remove = r->remove;
}

static void poll_refresh(void) {
    SDL_LockMutex(g_lock);
    int pending = g_refresh_pending;
    g_refresh_pending = 0;
    SDL_UnlockMutex(g_lock);
    if (pending) package_refresh_states();
}

void package_row_status(int platform, int arch, pkg_row_t *o) {
    memset(o, 0, sizeof(*o));
    if (!g_ready) return;
    poll_refresh();
    SDL_LockMutex(g_lock);
    const req_t *own = find_row_req(platform, arch);
    if (own != NULL) {
        fill_row(own, o);
        o->owned = 1;
    } else if (platform >= 0 && arch >= 0 && (own = find_row_req(platform, -1)) != NULL) {
        int idx = -1;
        for (int k = 0; k < own->job_count; k++) if (own->jobs[k].arch == arch) { idx = k; break; }
        if (idx >= 0 && own->jstate[idx] != 2) {
            o->kind = own->paused ? PKG_ROW_PAUSED : (own->jstate[idx] == 1 ? PKG_ROW_ACTIVE : PKG_ROW_QUEUED);
            o->percent = own->jpct[idx];
            o->extracting = own->jstate[idx] == 1 && own->jextr[idx];
            o->remove = own->remove;
            if (own->bytes_ok && !own->remove) {
                o->bytes_total = own->size[idx];
                o->bytes_done = own->size[idx] * (unsigned long long)own->jpct[idx] / 100ull;
                if (o->bytes_total > 0) o->percent = (int)(o->bytes_done * 100ull / o->bytes_total);
            }
        }
    } else if (platform >= 0 && arch < 0) {
        int n = 0, sum = 0, any_active = 0, any_queued = 0, remove_flag = 0, bytes_missing = 0;
        unsigned long long bd = 0, bt = 0;
        for (int i = 0; i < g_req_count; i++) {
            const req_t *r = &g_reqs[i];
            if (r->platform != platform) continue;
            pkg_row_t t;
            memset(&t, 0, sizeof(t));
            fill_row(r, &t);
            n++;
            sum += t.percent;
            if (t.bytes_total > 0) { bd += t.bytes_done; bt += t.bytes_total; } else bytes_missing = 1;
            if (t.kind == PKG_ROW_ACTIVE) any_active = 1;
            else if (t.kind == PKG_ROW_QUEUED) any_queued = 1;
            if (r->remove) remove_flag = 1;
        }
        if (n > 0) {
            o->kind = any_active ? PKG_ROW_ACTIVE : (any_queued ? PKG_ROW_QUEUED : PKG_ROW_PAUSED);
            o->percent = sum / n;
            if (!bytes_missing && bt > 0) { o->bytes_done = bd; o->bytes_total = bt; o->percent = (int)(bd * 100ull / bt); }
            o->remove = remove_flag;
        }
    }
    SDL_UnlockMutex(g_lock);
}

static void restore_queue(void) {
    char path[PATH_CAP], line[PATH_CAP * 4];
    queue_file(path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (!f) return;
    req_t *cur = NULL;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *save = NULL;
        char *tag = strtok_r(line, "\t", &save);
        if (tag == NULL) continue;
        if (strcmp(tag, "R") == 0) {
            char *pl = strtok_r(NULL, "\t", &save);
            char *ar = strtok_r(NULL, "\t", &save);
            char *dn = strtok_r(NULL, "\t", &save);
            char *cp = strtok_r(NULL, "\t", &save);
            cur = NULL;
            if (!pl || !ar || !dn || !cp) continue;
            int platform = atoi(pl), arch = atoi(ar);
            if (platform >= PKG_PLATFORM_COUNT) continue;
            cur = new_req(platform, arch, 0);
            if (cur == NULL) continue;
            (void)dn;
            (void)cp;
            cur->paused = 1;
        } else if (strcmp(tag, "J") == 0 && cur != NULL) {
            char *kind = strtok_r(NULL, "\t", &save);
            char *arch = strtok_r(NULL, "\t", &save);
            char *file = strtok_r(NULL, "\t", &save);
            char *label = strtok_r(NULL, "\t", &save);
            char *parent = strtok_r(NULL, "\t", &save);
            char *name = strtok_r(NULL, "\t", &save);
            if (!kind || !arch || !file || !label || !parent || !name) continue;
            int k = atoi(kind);
            if (k < KIND_CLANG || k > KIND_SDK) continue;
            add_job(cur, 1, (kind_t)k, file, label, parent, name, atoi(arch));
        }
    }
    fclose(f);
    for (int i = g_req_count - 1; i >= 0; i--) {
        req_t *r = &g_reqs[i];
        if (r->job_count == 0) { remove_req(r); continue; }
        for (int k = 0; k < r->job_count; k++) {
            char dest[PATH_CAP];
            snprintf(dest, sizeof(dest), "%s/%s", r->jobs[k].dest_parent, r->jobs[k].dest_name);
            if (r->jobs[k].install && component_ok(r->jobs[k].kind, dest)) { r->jstate[k] = 2; r->jpct[k] = 100; }
        }
    }
    if (g_req_count == 0) remove(path);
}

const char *package_platform_name(int p) { return PLATFORMS[p].name; }
int package_platform_arch_count(int p) { return PLATFORMS[p].arch_count; }
int package_platform_has_archs(int p) { return PLATFORMS[p].arch_count > 0; }
const char *package_arch_name(int p, int a) { return PLATFORMS[p].arch[a]; }
const char *package_host_text(void) { return g_host_text; }
int package_host_supported(void) { return g_host_supported; }
pkg_state_t package_host_compiler_state(void) { return g_host_clang_state; }
unsigned long long package_states_revision(void) { return g_states_rev; }
int package_is_busy(void) { return g_req_count > 0; }

pkg_state_t package_arch_state(int p, int a) {
    return g_arch_state[p][PLATFORMS[p].arch_count ? a : 0];
}

pkg_state_t package_platform_state(int p) {
    int count = PLATFORMS[p].arch_count ? PLATFORMS[p].arch_count : 1;
    int installed = 0, any = 0;
    for (int a = 0; a < count; a++) {
        pkg_state_t s = g_arch_state[p][a];
        if (s == PKG_STATE_UNAVAILABLE) return PKG_STATE_UNAVAILABLE;
        if (s == PKG_STATE_INSTALLED) installed++;
        if (s != PKG_STATE_NOT_INSTALLED) any = 1;
    }
    if (installed == count) return PKG_STATE_INSTALLED;
    return any ? PKG_STATE_PARTIAL : PKG_STATE_NOT_INSTALLED;
}

void package_get_status(pkg_status_t *out) {
    memset(out, 0, sizeof(*out));
    if (!g_ready) return;
    poll_refresh();
    SDL_LockMutex(g_lock);
    out->busy = g_req_count > 0;
    out->message_kind = g_msg_kind;
    snprintf(out->message, sizeof(out->message), "%s", g_msg);
    out->revision = g_status_rev;
    SDL_UnlockMutex(g_lock);
}

void package_manager_init(void) {
    if (g_ready) return;
    g_shutdown = 0;
    g_lock = SDL_CreateMutex();
    {
        int cores = SDL_GetCPUCount();
        g_worker_limit = cores < 1 ? 1 : (cores > MAX_WORKERS ? MAX_WORKERS : cores);
    }
    detect_host();
    size_t size = 0;
    unsigned char *pem = resource_file_read("certs/cacert.pem", &size);
    if (pem) {
        rebax_https_set_ca_pem(pem, (unsigned long)size);
        free(pem);
    }
    g_ready = 1;
    package_refresh_states();
    restore_queue();
}

void package_manager_shutdown(void) {
    if (!g_ready) return;
    SDL_LockMutex(g_lock);
    g_shutdown = 1;
    for (int i = 0; i < MAX_WORKERS; i++) g_slots[i].cancel = 1;
    SDL_UnlockMutex(g_lock);
    for (int i = 0; i < MAX_WORKERS; i++) {
        if (g_slots[i].thread) { SDL_WaitThread(g_slots[i].thread, NULL); g_slots[i].thread = NULL; }
        g_slots[i].running = 0;
    }
    save_queue();
    g_req_count = 0;
    SDL_DestroyMutex(g_lock);
    g_lock = NULL;
    g_ready = 0;
}
