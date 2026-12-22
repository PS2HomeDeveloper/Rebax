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

#ifndef CODE_BUFFER_H
#define CODE_BUFFER_H

#include <stddef.h>

typedef struct {
    size_t pos;
    char *removed;
    size_t removed_length;
    char *inserted;
    size_t inserted_length;
    size_t cursor_before;
    size_t cursor_after;
    unsigned group;
} code_edit_t;

typedef struct {
    char *text;
    size_t length;
    size_t capacity;
    unsigned revision;
    size_t *lines;
    int line_total;
    int line_capacity;
    unsigned lines_revision;
    code_edit_t *undo;
    int undo_count;
    int undo_capacity;
    code_edit_t *redo;
    int redo_count;
    int redo_capacity;
    unsigned group;
    int save_point;
    int save_valid;
} code_buffer_t;

void code_buffer_init(code_buffer_t *buffer);
void code_buffer_free(code_buffer_t *buffer);
int code_buffer_set_text(code_buffer_t *buffer, const char *text, size_t length);
int code_buffer_replace(code_buffer_t *buffer, size_t pos, size_t remove, const char *insert, size_t insert_length,
                        size_t cursor_before, size_t cursor_after);
void code_buffer_new_group(code_buffer_t *buffer);
int code_buffer_undo(code_buffer_t *buffer, size_t *cursor);
int code_buffer_redo(code_buffer_t *buffer, size_t *cursor);
int code_buffer_can_undo(const code_buffer_t *buffer);
int code_buffer_can_redo(const code_buffer_t *buffer);
void code_buffer_mark_saved(code_buffer_t *buffer);
int code_buffer_dirty(const code_buffer_t *buffer);

int code_buffer_line_count(code_buffer_t *buffer);
size_t code_buffer_line_start(code_buffer_t *buffer, int line);
size_t code_buffer_line_end(code_buffer_t *buffer, int line);
int code_buffer_line_of(code_buffer_t *buffer, size_t pos);

size_t code_buffer_utf8_prev(const code_buffer_t *buffer, size_t pos);
size_t code_buffer_utf8_next(const code_buffer_t *buffer, size_t pos);

long code_buffer_find(const code_buffer_t *buffer, const char *needle, size_t needle_length, size_t from,
                      int forward, int match_case, int whole_word, int wrap);
int code_buffer_count_matches(const code_buffer_t *buffer, const char *needle, size_t needle_length,
                              int match_case, int whole_word, size_t cursor, int *index_out);

#endif
