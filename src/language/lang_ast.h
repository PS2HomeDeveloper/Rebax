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

#ifndef LANG_AST_H
#define LANG_AST_H

#include "language/language.h"

typedef enum {
    T_EOF, T_INT, T_FLOAT, T_STRING, T_IDENT, T_PUNCT
} lang_token_kind_t;

typedef struct {
    lang_token_kind_t kind;
    char text[64];
    long long i;
    double f;
    char *str;
    int line;
} lang_token_t;

typedef enum {
    N_INT, N_FLOAT, N_STRING, N_VAR, N_UNARY, N_BINARY, N_ASSIGN, N_INCDEC, N_CALL, N_CAST, N_TERNARY,
    S_DECL, S_EXPR, S_BLOCK, S_IF, S_WHILE, S_FOR, S_RETURN, S_BREAK, S_CONTINUE, S_EMPTY
} lang_node_kind_t;

typedef struct lang_node {
    lang_node_kind_t kind;
    int line;
    char op[4];
    int prefix;
    lang_type_t type;
    long long i;
    double f;
    char *text;
    struct lang_node *a, *b, *c, *d;
    struct lang_node **list;
    int count;
    struct lang_node *next_alloc;
} lang_node_t;

typedef struct {
    char *name;
    lang_type_t type;
    lang_type_t params[8];
    char *param_names[8];
    int param_count;
    lang_node_t *body;
} lang_function_t;

struct lang_program {
    lang_dialect_t dialect;
    lang_node_t *allocations;
    char **strings;
    int string_count;
    int string_cap;
    lang_function_t *functions;
    int function_count;
    int function_cap;
    lang_node_t **globals;
    int global_count;
    int global_cap;
};

#endif
