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

#ifndef LANGUAGE_H
#define LANGUAGE_H

#include <stddef.h>

typedef enum { LANG_DIALECT_C, LANG_DIALECT_CPP } lang_dialect_t;

typedef enum { LANG_VOID, LANG_INT, LANG_FLOAT, LANG_STRING } lang_type_t;

typedef struct {
    lang_type_t type;
    long long i;
    double f;
    const char *s;
} lang_value_t;

typedef struct lang_program lang_program_t;
typedef struct lang_vm lang_vm_t;

typedef int (*lang_builtin_fn)(lang_vm_t *vm, const lang_value_t *args, int argc, lang_value_t *result, void *user);
typedef void (*lang_output_fn)(const char *text, void *user);
typedef int (*lang_unknown_fn)(const char *name, void *user);

lang_program_t *lang_parse(const char *source, lang_dialect_t dialect, char *error, size_t error_cap);
void lang_program_free(lang_program_t *program);
int lang_program_has_function(const lang_program_t *program, const char *name);

lang_vm_t *lang_vm_create(const lang_program_t *program);
void lang_vm_destroy(lang_vm_t *vm);
int lang_vm_register(lang_vm_t *vm, const char *name, lang_builtin_fn fn, void *user);
void lang_vm_register_standard(lang_vm_t *vm);
void lang_vm_set_output(lang_vm_t *vm, lang_output_fn output, void *user);
void lang_vm_set_unknown_handler(lang_vm_t *vm, lang_unknown_fn handler, void *user);
void lang_vm_set_step_limit(lang_vm_t *vm, long long steps);
void lang_vm_write(lang_vm_t *vm, const char *text);
int lang_vm_fail(lang_vm_t *vm, const char *message);
int lang_vm_run(lang_vm_t *vm, const char *entry, int *exit_code, char *error, size_t error_cap);

#endif
