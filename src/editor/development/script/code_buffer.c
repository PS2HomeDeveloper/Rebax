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

#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "editor/development/script/code_buffer.h"

#define CODE_BUFFER_MAX_BYTES (16u * 1024u * 1024u)
#define CODE_BUFFER_MAX_UNDO 4000

static int is_word_byte(unsigned char c) { return isalnum(c) || c == '_' || c >= 0x80; }

static int reserve_text(code_buffer_t *buffer, size_t needed) {
    size_t capacity = buffer->capacity;
    char *grown;
    if (needed + 1 <= capacity) return 1;
    if (needed > CODE_BUFFER_MAX_BYTES) return 0;
    if (capacity < 4096) capacity = 4096;
    while (capacity < needed + 1) capacity *= 2;
    grown = (char *)realloc(buffer->text, capacity);
    if (grown == NULL) return 0;
    buffer->text = grown;
    buffer->capacity = capacity;
    return 1;
}

static void free_edit(code_edit_t *edit) {
    free(edit->removed);
    free(edit->inserted);
    edit->removed = edit->inserted = NULL;
}

static void clear_list(code_edit_t *list, int *count) {
    for (int i = 0; i < *count; i++) free_edit(&list[i]);
    *count = 0;
}

static int push_edit(code_edit_t **list, int *count, int *capacity, const code_edit_t *edit) {
    if (*count == *capacity) {
        int grown = *capacity == 0 ? 64 : *capacity * 2;
        code_edit_t *bigger = (code_edit_t *)realloc(*list, sizeof(code_edit_t) * (size_t)grown);
        if (bigger == NULL) return 0;
        *list = bigger;
        *capacity = grown;
    }
    (*list)[(*count)++] = *edit;
    return 1;
}

static char *copy_bytes(const char *bytes, size_t count) {
    char *copy;
    if (count == 0) return NULL;
    copy = (char *)malloc(count);
    if (copy != NULL) memcpy(copy, bytes, count);
    return copy;
}

static int apply(code_buffer_t *buffer, size_t pos, size_t remove, const char *insert, size_t insert_length) {
    if (!reserve_text(buffer, buffer->length - remove + insert_length)) return 0;
    memmove(buffer->text + pos + insert_length, buffer->text + pos + remove, buffer->length - pos - remove);
    if (insert_length > 0) memcpy(buffer->text + pos, insert, insert_length);
    buffer->length = buffer->length - remove + insert_length;
    buffer->text[buffer->length] = '\0';
    buffer->revision++;
    return 1;
}

void code_buffer_init(code_buffer_t *buffer) {
    memset(buffer, 0, sizeof(*buffer));
    reserve_text(buffer, 0);
    buffer->text[0] = '\0';
    buffer->save_valid = 1;
    buffer->group = 1;
}

void code_buffer_free(code_buffer_t *buffer) {
    clear_list(buffer->undo, &buffer->undo_count);
    clear_list(buffer->redo, &buffer->redo_count);
    free(buffer->undo);
    free(buffer->redo);
    free(buffer->lines);
    free(buffer->text);
    memset(buffer, 0, sizeof(*buffer));
}

int code_buffer_set_text(code_buffer_t *buffer, const char *text, size_t length) {
    if (!reserve_text(buffer, length)) return 0;
    clear_list(buffer->undo, &buffer->undo_count);
    clear_list(buffer->redo, &buffer->redo_count);
    if (length > 0) memcpy(buffer->text, text, length);
    buffer->length = length;
    buffer->text[length] = '\0';
    buffer->revision++;
    buffer->save_point = 0;
    buffer->save_valid = 1;
    return 1;
}

void code_buffer_new_group(code_buffer_t *buffer) { buffer->group++; }

int code_buffer_replace(code_buffer_t *buffer, size_t pos, size_t remove, const char *insert, size_t insert_length,
                        size_t cursor_before, size_t cursor_after) {
    code_edit_t edit;
    if (pos > buffer->length) return 0;
    if (remove > buffer->length - pos) remove = buffer->length - pos;
    if (remove == 0 && insert_length == 0) return 1;
    if (buffer->length - remove + insert_length > CODE_BUFFER_MAX_BYTES) return 0;
    memset(&edit, 0, sizeof(edit));
    edit.pos = pos;
    edit.removed = copy_bytes(buffer->text + pos, remove);
    edit.removed_length = remove;
    edit.inserted = copy_bytes(insert, insert_length);
    edit.inserted_length = insert_length;
    edit.cursor_before = cursor_before;
    edit.cursor_after = cursor_after;
    edit.group = buffer->group;
    if ((remove > 0 && edit.removed == NULL) || (insert_length > 0 && edit.inserted == NULL)) { free_edit(&edit); return 0; }
    if (!apply(buffer, pos, remove, insert, insert_length)) { free_edit(&edit); return 0; }
    if (buffer->redo_count > 0) {
        clear_list(buffer->redo, &buffer->redo_count);
        if (buffer->save_valid && buffer->undo_count < buffer->save_point) buffer->save_valid = 0;
    }
    if (buffer->undo_count == CODE_BUFFER_MAX_UNDO) {
        free_edit(&buffer->undo[0]);
        memmove(buffer->undo, buffer->undo + 1, sizeof(code_edit_t) * (size_t)(CODE_BUFFER_MAX_UNDO - 1));
        buffer->undo_count--;
        buffer->save_point--;
        if (buffer->save_point < 0) buffer->save_valid = 0;
    }
    if (!push_edit(&buffer->undo, &buffer->undo_count, &buffer->undo_capacity, &edit)) { free_edit(&edit); return 0; }
    return 1;
}

int code_buffer_undo(code_buffer_t *buffer, size_t *cursor) {
    unsigned group;
    if (buffer->undo_count == 0) return 0;
    group = buffer->undo[buffer->undo_count - 1].group;
    while (buffer->undo_count > 0 && buffer->undo[buffer->undo_count - 1].group == group) {
        code_edit_t edit = buffer->undo[--buffer->undo_count];
        apply(buffer, edit.pos, edit.inserted_length, edit.removed, edit.removed_length);
        if (cursor != NULL) *cursor = edit.cursor_before;
        if (!push_edit(&buffer->redo, &buffer->redo_count, &buffer->redo_capacity, &edit)) free_edit(&edit);
    }
    buffer->group++;
    if (cursor != NULL && *cursor > buffer->length) *cursor = buffer->length;
    return 1;
}

int code_buffer_redo(code_buffer_t *buffer, size_t *cursor) {
    unsigned group;
    if (buffer->redo_count == 0) return 0;
    group = buffer->redo[buffer->redo_count - 1].group;
    while (buffer->redo_count > 0 && buffer->redo[buffer->redo_count - 1].group == group) {
        code_edit_t edit = buffer->redo[--buffer->redo_count];
        apply(buffer, edit.pos, edit.removed_length, edit.inserted, edit.inserted_length);
        if (cursor != NULL) *cursor = edit.cursor_after;
        if (!push_edit(&buffer->undo, &buffer->undo_count, &buffer->undo_capacity, &edit)) free_edit(&edit);
    }
    buffer->group++;
    if (cursor != NULL && *cursor > buffer->length) *cursor = buffer->length;
    return 1;
}

int code_buffer_can_undo(const code_buffer_t *buffer) { return buffer->undo_count > 0; }
int code_buffer_can_redo(const code_buffer_t *buffer) { return buffer->redo_count > 0; }

void code_buffer_mark_saved(code_buffer_t *buffer) {
    buffer->save_point = buffer->undo_count;
    buffer->save_valid = 1;
    buffer->group++;
}

int code_buffer_dirty(const code_buffer_t *buffer) {
    return !buffer->save_valid || buffer->undo_count != buffer->save_point;
}

static void rebuild_lines(code_buffer_t *buffer) {
    int total = 1;
    size_t i;
    const char *p = buffer->text, *end = buffer->text + buffer->length;
    if (buffer->lines != NULL && buffer->lines_revision == buffer->revision) return;
    while ((p = (const char *)memchr(p, '\n', (size_t)(end - p))) != NULL) { total++; p++; }
    if (total > buffer->line_capacity) {
        int capacity = buffer->line_capacity < 256 ? 256 : buffer->line_capacity;
        size_t *bigger;
        while (capacity < total) capacity *= 2;
        bigger = (size_t *)realloc(buffer->lines, sizeof(size_t) * (size_t)capacity);
        if (bigger == NULL) { total = buffer->line_capacity; if (total < 1) return; }
        else { buffer->lines = bigger; buffer->line_capacity = capacity; }
    }
    buffer->line_total = 0;
    buffer->lines[buffer->line_total++] = 0;
    for (i = 0; i < buffer->length && buffer->line_total < buffer->line_capacity; i++)
        if (buffer->text[i] == '\n') buffer->lines[buffer->line_total++] = i + 1;
    buffer->lines_revision = buffer->revision;
}

int code_buffer_line_count(code_buffer_t *buffer) { rebuild_lines(buffer); return buffer->line_total; }

size_t code_buffer_line_start(code_buffer_t *buffer, int line) {
    rebuild_lines(buffer);
    if (line < 0) line = 0;
    if (line >= buffer->line_total) line = buffer->line_total - 1;
    return buffer->lines[line];
}

size_t code_buffer_line_end(code_buffer_t *buffer, int line) {
    size_t start = code_buffer_line_start(buffer, line);
    if (line + 1 < buffer->line_total) return buffer->lines[line + 1] - 1;
    (void)start;
    return buffer->length;
}

int code_buffer_line_of(code_buffer_t *buffer, size_t pos) {
    int low = 0, high;
    rebuild_lines(buffer);
    high = buffer->line_total - 1;
    while (low < high) {
        int mid = (low + high + 1) / 2;
        if (buffer->lines[mid] <= pos) low = mid; else high = mid - 1;
    }
    return low;
}

size_t code_buffer_utf8_prev(const code_buffer_t *buffer, size_t pos) {
    if (pos == 0) return 0;
    pos--;
    while (pos > 0 && ((unsigned char)buffer->text[pos] & 0xC0) == 0x80) pos--;
    return pos;
}

size_t code_buffer_utf8_next(const code_buffer_t *buffer, size_t pos) {
    if (pos >= buffer->length) return buffer->length;
    pos++;
    while (pos < buffer->length && ((unsigned char)buffer->text[pos] & 0xC0) == 0x80) pos++;
    return pos;
}

static int match_at(const code_buffer_t *buffer, size_t pos, const char *needle, size_t n, int match_case, int whole_word) {
    if (pos + n > buffer->length) return 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char a = (unsigned char)buffer->text[pos + i], b = (unsigned char)needle[i];
        if (match_case ? a != b : tolower(a) != tolower(b)) return 0;
    }
    if (whole_word) {
        if (pos > 0 && is_word_byte((unsigned char)buffer->text[pos - 1])) return 0;
        if (pos + n < buffer->length && is_word_byte((unsigned char)buffer->text[pos + n])) return 0;
    }
    return 1;
}

long code_buffer_find(const code_buffer_t *buffer, const char *needle, size_t needle_length, size_t from,
                      int forward, int match_case, int whole_word, int wrap) {
    if (needle_length == 0 || needle_length > buffer->length) return -1;
    if (from > buffer->length) from = buffer->length;
    if (forward) {
        for (size_t p = from; p + needle_length <= buffer->length; p++)
            if (match_at(buffer, p, needle, needle_length, match_case, whole_word)) return (long)p;
        if (wrap)
            for (size_t p = 0; p < from && p + needle_length <= buffer->length; p++)
                if (match_at(buffer, p, needle, needle_length, match_case, whole_word)) return (long)p;
    } else {
        for (size_t p = from; p > 0;) {
            p--;
            if (match_at(buffer, p, needle, needle_length, match_case, whole_word)) return (long)p;
        }
        if (wrap)
            for (size_t p = buffer->length; p > from;) {
                p--;
                if (match_at(buffer, p, needle, needle_length, match_case, whole_word)) return (long)p;
            }
    }
    return -1;
}

int code_buffer_count_matches(const code_buffer_t *buffer, const char *needle, size_t needle_length,
                              int match_case, int whole_word, size_t cursor, int *index_out) {
    int count = 0, index = 0;
    if (needle_length == 0) { if (index_out) *index_out = 0; return 0; }
    for (size_t p = 0; p + needle_length <= buffer->length;) {
        if (match_at(buffer, p, needle, needle_length, match_case, whole_word)) {
            count++;
            if (p <= cursor) index = count;
            p += needle_length;
        } else p++;
    }
    if (index_out) *index_out = index;
    return count;
}
