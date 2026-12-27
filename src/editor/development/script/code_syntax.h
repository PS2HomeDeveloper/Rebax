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

#ifndef CODE_SYNTAX_H
#define CODE_SYNTAX_H

#include <stddef.h>

#define CODE_STATE_BLOCK_COMMENT 1
#define CODE_STATE_MACRO_CONTINUED 2

typedef enum {
    CODE_SYMBOL_FUNCTION,
    CODE_SYMBOL_TYPE,
    CODE_SYMBOL_MACRO,
    CODE_SYMBOL_CONSTANT,
    CODE_SYMBOL_VARIABLE
} code_symbol_kind_t;

typedef struct {
    unsigned name_offset;
    unsigned signature_offset;
    unsigned char kind;
    unsigned char origin;
    unsigned char name_length;
    unsigned char function_like;
} code_symbol_t;

typedef struct {
    code_symbol_t *items;
    int count;
    int capacity;
    int *order;
    char *pool;
    size_t pool_length;
    size_t pool_capacity;
    unsigned hash;
} code_symbols_t;

void code_symbols_init(code_symbols_t *symbols);
void code_symbols_free(code_symbols_t *symbols);
void code_symbols_clear(code_symbols_t *symbols);
void code_symbols_scan(code_symbols_t *symbols, const char *text, size_t length, int origin);
void code_symbols_finish(code_symbols_t *symbols);
const code_symbol_t *code_symbols_find(const code_symbols_t *symbols, const char *name, int length);
const char *code_symbol_name(const code_symbols_t *symbols, const code_symbol_t *symbol);
const char *code_symbol_signature(const code_symbols_t *symbols, const code_symbol_t *symbol);

int code_syntax_colorize(const char *text, int length, unsigned char *rgb, int state_in,
                         const code_symbols_t *document, const code_symbols_t *headers);

void code_syntax_set_light(int light);
int code_syntax_is_keyword(const char *text, int length);
const char *const *code_syntax_keywords(int *count);
const char *const *code_syntax_types(int *count);

#endif
