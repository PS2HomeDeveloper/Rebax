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

#ifndef CODE_COMPLETE_H
#define CODE_COMPLETE_H

#include <stddef.h>

#include "editor/development/script/code_syntax.h"

typedef enum {
    CODE_CANDIDATE_KEYWORD,
    CODE_CANDIDATE_FUNCTION,
    CODE_CANDIDATE_TYPE,
    CODE_CANDIDATE_MACRO,
    CODE_CANDIDATE_CONSTANT,
    CODE_CANDIDATE_VARIABLE,
    CODE_CANDIDATE_SNIPPET,
    CODE_CANDIDATE_WORD,
    CODE_CANDIDATE_FILE
} code_candidate_kind_t;

typedef struct {
    char label[64];
    char detail[200];
    char insert[300];
    unsigned char kind;
} code_candidate_t;

void code_complete_shutdown(void);
void code_complete_refresh_headers(const char *text, size_t length, const char *document_path);
const code_symbols_t *code_complete_headers(void);

int code_complete_query(const char *prefix, int prefix_length, const code_symbols_t *document,
                        const char *text, size_t text_length, size_t word_start, int member,
                        code_candidate_t *out, int max);
int code_complete_query_include(const char *prefix, int prefix_length, code_candidate_t *out, int max);

int code_complete_signature(const code_symbols_t *document, const char *text, size_t cursor,
                            char *name_out, size_t name_capacity, char *signature_out, size_t signature_capacity,
                            int *parameter_index);

#endif
