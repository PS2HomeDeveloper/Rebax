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

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "editor/development/script/code_syntax.h"

#define MAX_SYMBOLS 40000
#define MAX_SIGNATURE 200

static unsigned char COLOR_TEXT[3] = { 212, 218, 228 };
static unsigned char COLOR_COMMENT[3] = { 106, 153, 85 };
static unsigned char COLOR_NOTE[3] = { 232, 192, 96 };
static unsigned char COLOR_DOC_TAG[3] = { 118, 176, 150 };
static unsigned char COLOR_STRING[3] = { 206, 145, 120 };
static unsigned char COLOR_ESCAPE[3] = { 215, 186, 125 };
static unsigned char COLOR_FORMAT[3] = { 86, 200, 214 };
static unsigned char COLOR_NUMBER[3] = { 181, 206, 168 };
static unsigned char COLOR_CONTROL[3] = { 197, 134, 192 };
static unsigned char COLOR_KEYWORD[3] = { 86, 156, 214 };
static unsigned char COLOR_TYPE[3] = { 78, 201, 176 };
static unsigned char COLOR_FUNCTION[3] = { 220, 220, 170 };
static unsigned char COLOR_MACRO[3] = { 189, 160, 235 };
static unsigned char COLOR_CONSTANT[3] = { 79, 193, 255 };
static unsigned char COLOR_MEMBER[3] = { 156, 220, 254 };
static unsigned char COLOR_DIRECTIVE[3] = { 197, 134, 192 };
static unsigned char COLOR_INCLUDE[3] = { 206, 145, 120 };
static unsigned char COLOR_PUNCT[3] = { 150, 160, 176 };
static unsigned char COLOR_OPERATOR[3] = { 196, 202, 214 };

static const unsigned char SYNTAX_DARK[19][3] = { {212,218,228}, {106,153,85}, {232,192,96}, {118,176,150}, {206,145,120}, {215,186,125}, {86,200,214}, {181,206,168}, {197,134,192}, {86,156,214}, {78,201,176}, {220,220,170}, {189,160,235}, {79,193,255}, {156,220,254}, {197,134,192}, {206,145,120}, {150,160,176}, {196,202,214} };
static const unsigned char SYNTAX_LIGHT[19][3] = { {30,34,42}, {0,128,0}, {160,110,0}, {0,110,90}, {163,21,21}, {170,90,0}, {0,120,150}, {9,134,88}, {175,0,219}, {0,80,200}, {38,127,153}, {121,94,38}, {120,60,180}, {0,112,193}, {0,16,128}, {175,0,219}, {163,21,21}, {80,90,110}, {60,66,80} };

void code_syntax_set_light(int light) {
    unsigned char *targets[19] = { COLOR_TEXT, COLOR_COMMENT, COLOR_NOTE, COLOR_DOC_TAG, COLOR_STRING, COLOR_ESCAPE, COLOR_FORMAT, COLOR_NUMBER, COLOR_CONTROL, COLOR_KEYWORD, COLOR_TYPE, COLOR_FUNCTION, COLOR_MACRO, COLOR_CONSTANT, COLOR_MEMBER, COLOR_DIRECTIVE, COLOR_INCLUDE, COLOR_PUNCT, COLOR_OPERATOR };
    const unsigned char (*set)[3] = light ? SYNTAX_LIGHT : SYNTAX_DARK;
    for (int i = 0; i < 19; i++) memcpy(targets[i], set[i], 3);
}

static const char *const g_control_words[] = {
    "break", "case", "catch", "continue", "default", "do", "else", "for", "goto",
    "if", "return", "switch", "throw", "try", "while", "co_await", "co_return", "co_yield"
};

static const char *const g_keyword_words[] = {
    "alignas", "alignof", "asm", "auto", "bool", "char", "class", "const", "constexpr", "consteval",
    "constinit", "const_cast", "decltype", "delete", "double", "dynamic_cast", "enum", "explicit",
    "export", "extern", "false", "final", "float", "friend", "inline", "int", "long", "mutable",
    "namespace", "new", "noexcept", "nullptr", "operator", "override", "private", "protected",
    "public", "register", "reinterpret_cast", "restrict", "short", "signed", "sizeof", "static",
    "static_assert", "static_cast", "struct", "template", "this", "thread_local", "true", "typedef",
    "typeid", "typename", "union", "unsigned", "using", "virtual", "void", "volatile", "wchar_t",
    "concept", "requires", "_Bool", "_Atomic", "_Alignas", "_Generic", "_Noreturn", "_Static_assert",
    "defined", "__attribute__", "__declspec"
};

static const char *const g_type_words[] = {
    "size_t", "ssize_t", "ptrdiff_t", "intptr_t", "uintptr_t", "FILE", "va_list", "time_t",
    "int8_t", "int16_t", "int32_t", "int64_t", "uint8_t", "uint16_t", "uint32_t", "uint64_t"
};

static int word_in(const char *const *list, size_t count, const char *text, int length) {
    for (size_t i = 0; i < count; i++)
        if ((int)strlen(list[i]) == length && memcmp(list[i], text, (size_t)length) == 0) return 1;
    return 0;
}

#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))

int code_syntax_is_keyword(const char *text, int length) {
    return word_in(g_control_words, COUNT_OF(g_control_words), text, length) ||
           word_in(g_keyword_words, COUNT_OF(g_keyword_words), text, length);
}

const char *const *code_syntax_keywords(int *count) {
    static const char *all[COUNT_OF(g_control_words) + COUNT_OF(g_keyword_words)];
    static int filled = 0;
    if (!filled) {
        size_t n = 0;
        for (size_t i = 0; i < COUNT_OF(g_control_words); i++) all[n++] = g_control_words[i];
        for (size_t i = 0; i < COUNT_OF(g_keyword_words); i++) all[n++] = g_keyword_words[i];
        filled = 1;
    }
    *count = (int)(COUNT_OF(g_control_words) + COUNT_OF(g_keyword_words));
    return all;
}

const char *const *code_syntax_types(int *count) {
    *count = (int)COUNT_OF(g_type_words);
    return g_type_words;
}

static void paint(unsigned char *rgb, int start, int end, const unsigned char *color) {
    if (rgb == NULL) return;
    for (int i = start; i < end; i++) {
        rgb[i * 3] = color[0];
        rgb[i * 3 + 1] = color[1];
        rgb[i * 3 + 2] = color[2];
    }
}

static int is_ident_start(unsigned char c) { return isalpha(c) || c == '_'; }
static int is_ident_char(unsigned char c) { return isalnum(c) || c == '_'; }

void code_symbols_init(code_symbols_t *symbols) { memset(symbols, 0, sizeof(*symbols)); }

void code_symbols_clear(code_symbols_t *symbols) {
    symbols->count = 0;
    symbols->pool_length = 0;
    symbols->hash = 0;
}

void code_symbols_free(code_symbols_t *symbols) {
    free(symbols->items);
    free(symbols->order);
    free(symbols->pool);
    memset(symbols, 0, sizeof(*symbols));
}

static unsigned add_pool(code_symbols_t *symbols, const char *text, size_t length) {
    size_t need = symbols->pool_length + length + 1;
    if (need > symbols->pool_capacity) {
        size_t capacity = symbols->pool_capacity < 4096 ? 4096 : symbols->pool_capacity;
        char *grown;
        while (capacity < need) capacity *= 2;
        grown = (char *)realloc(symbols->pool, capacity);
        if (grown == NULL) return 0xFFFFFFFFu;
        symbols->pool = grown;
        symbols->pool_capacity = capacity;
    }
    {
        unsigned offset = (unsigned)symbols->pool_length;
        memcpy(symbols->pool + offset, text, length);
        symbols->pool[offset + length] = '\0';
        symbols->pool_length = need;
        return offset;
    }
}

static void add_symbol(code_symbols_t *symbols, const char *name, int name_length, int kind, int origin,
                       const char *signature, size_t signature_length, int function_like) {
    code_symbol_t *item;
    unsigned name_offset, signature_offset = 0xFFFFFFFFu;
    if (name_length <= 0 || name_length > 60 || symbols->count >= MAX_SYMBOLS) return;
    if (symbols->count == symbols->capacity) {
        int capacity = symbols->capacity == 0 ? 256 : symbols->capacity * 2;
        code_symbol_t *grown = (code_symbol_t *)realloc(symbols->items, sizeof(code_symbol_t) * (size_t)capacity);
        if (grown == NULL) return;
        symbols->items = grown;
        symbols->capacity = capacity;
    }
    name_offset = add_pool(symbols, name, (size_t)name_length);
    if (name_offset == 0xFFFFFFFFu) return;
    if (signature != NULL && signature_length > 0) signature_offset = add_pool(symbols, signature, signature_length);
    item = &symbols->items[symbols->count++];
    item->name_offset = name_offset;
    item->signature_offset = signature_offset;
    item->kind = (unsigned char)kind;
    item->origin = (unsigned char)origin;
    item->name_length = (unsigned char)name_length;
    item->function_like = (unsigned char)function_like;
    for (int i = 0; i < name_length; i++) symbols->hash = symbols->hash * 33u + (unsigned char)name[i];
    symbols->hash = symbols->hash * 31u + (unsigned)kind;
}

const char *code_symbol_name(const code_symbols_t *symbols, const code_symbol_t *symbol) {
    return symbols->pool + symbol->name_offset;
}

const char *code_symbol_signature(const code_symbols_t *symbols, const code_symbol_t *symbol) {
    return symbol->signature_offset == 0xFFFFFFFFu ? NULL : symbols->pool + symbol->signature_offset;
}

static const code_symbols_t *g_sort_symbols;

static int compare_order(const void *a, const void *b) {
    const code_symbol_t *x = &g_sort_symbols->items[*(const int *)a];
    const code_symbol_t *y = &g_sort_symbols->items[*(const int *)b];
    int result = strcmp(g_sort_symbols->pool + x->name_offset, g_sort_symbols->pool + y->name_offset);
    if (result != 0) return result;
    return (int)x->kind - (int)y->kind;
}

void code_symbols_finish(code_symbols_t *symbols) {
    int *order;
    if (symbols->count == 0) return;
    order = (int *)realloc(symbols->order, sizeof(int) * (size_t)symbols->count);
    if (order == NULL) return;
    symbols->order = order;
    for (int i = 0; i < symbols->count; i++) order[i] = i;
    g_sort_symbols = symbols;
    qsort(order, (size_t)symbols->count, sizeof(int), compare_order);
}

const code_symbol_t *code_symbols_find(const code_symbols_t *symbols, const char *name, int length) {
    int low = 0, high;
    if (symbols == NULL || symbols->order == NULL || symbols->count == 0 || length <= 0) return NULL;
    high = symbols->count - 1;
    while (low <= high) {
        int mid = (low + high) / 2;
        const code_symbol_t *item = &symbols->items[symbols->order[mid]];
        const char *other = symbols->pool + item->name_offset;
        int result = strncmp(other, name, (size_t)length);
        if (result == 0 && other[length] != '\0') result = 1;
        if (result == 0) {
            while (mid > 0) {
                const code_symbol_t *before = &symbols->items[symbols->order[mid - 1]];
                const char *before_name = symbols->pool + before->name_offset;
                if (strncmp(before_name, name, (size_t)length) != 0 || before_name[length] != '\0') break;
                mid--;
            }
            return &symbols->items[symbols->order[mid]];
        }
        if (result < 0) low = mid + 1; else high = mid - 1;
    }
    return NULL;
}

static size_t skip_quoted(const char *text, size_t length, size_t i, char quote) {
    i++;
    while (i < length && text[i] != '\n') {
        if (text[i] == '\\' && i + 1 < length) { i += 2; continue; }
        if (text[i++] == quote) break;
    }
    return i;
}

static size_t skip_blank(const char *text, size_t length, size_t i) {
    while (i < length && (text[i] == ' ' || text[i] == '\t' || text[i] == '\r' || text[i] == '\n')) i++;
    return i;
}

static long matching_paren(const char *text, size_t length, size_t open) {
    int depth = 0;
    size_t limit = open + 3000 < length ? open + 3000 : length;
    for (size_t i = open; i < limit; i++) {
        if (text[i] == '"' || text[i] == '\'') { i = skip_quoted(text, length, i, text[i]) - 1; continue; }
        if (text[i] == '(') depth++;
        else if (text[i] == ')') { depth--; if (depth == 0) return (long)i; }
        else if (text[i] == ';' || text[i] == '{') return -1;
    }
    return -1;
}

static size_t build_signature(const char *text, size_t from, size_t to, char *out, size_t capacity) {
    size_t n = 0, i = from;
    int space = 0;
    while (i <= to && isspace((unsigned char)text[i])) i++;
    for (;;) {
        size_t j = i;
        int upper = 0;
        while (j <= to && (isupper((unsigned char)text[j]) || text[j] == '_' || isdigit((unsigned char)text[j]))) { upper = 1; j++; }
        if (upper && j - i >= 3 && j <= to && isspace((unsigned char)text[j])) {
            size_t k = j;
            while (k <= to && isspace((unsigned char)text[k])) k++;
            if (k <= to && is_ident_start((unsigned char)text[k])) { i = k; continue; }
        }
        break;
    }
    for (; i <= to && n + 4 < capacity; i++) {
        unsigned char c = (unsigned char)text[i];
        if (c == '/' && i + 1 <= to && text[i + 1] == '*') {
            i += 2;
            while (i + 1 <= to && !(text[i] == '*' && text[i + 1] == '/')) i++;
            i++;
            space = 1;
            continue;
        }
        if (isspace(c)) { space = 1; continue; }
        if (space && n > 0 && c != ',' && c != ')' && out[n - 1] != '(') out[n++] = ' ';
        space = 0;
        out[n++] = (char)c;
    }
    if (i <= to && n + 4 < capacity + 1) { out[n++] = '.'; out[n++] = '.'; out[n++] = '.'; }
    out[n] = '\0';
    return n;
}

static int is_scan_keyword(const char *text, size_t start, size_t length, const char *word) {
    size_t n = strlen(word);
    return length == n && memcmp(text + start, word, n) == 0;
}

void code_symbols_scan(code_symbols_t *symbols, const char *text, size_t length, int origin) {
    unsigned char transparent[256];
    int stack_size = 0, depth = 0, paren = 0;
    long statement_start = -1;
    int typedef_mode = 0, previous = 0, enum_depth = -1, enum_pending = 0, expect_constant = 0;
    int pending_tag = 0, extern_seen = 0, extern_string = 0, line_start = 1;
    long last_start = -1, last_length = 0, pointer_start = -1, pointer_length = 0;
    size_t i = 0;
    char signature[MAX_SIGNATURE + 8];
    while (i < length) {
        unsigned char c = (unsigned char)text[i];
        if (c == '\n') { line_start = 1; i++; continue; }
        if (c == ' ' || c == '\t' || c == '\r') { i++; continue; }
        if (c == '#' && line_start) {
            size_t j = i + 1;
            size_t word_start, word_end;
            while (j < length && (text[j] == ' ' || text[j] == '\t')) j++;
            word_start = j;
            while (j < length && isalpha((unsigned char)text[j])) j++;
            word_end = j;
            if (word_end - word_start == 6 && memcmp(text + word_start, "define", 6) == 0) {
                size_t name_start;
                while (j < length && (text[j] == ' ' || text[j] == '\t')) j++;
                name_start = j;
                while (j < length && is_ident_char((unsigned char)text[j])) j++;
                if (j > name_start && is_ident_start((unsigned char)text[name_start])) {
                    int function_like = j < length && text[j] == '(';
                    size_t sig_length = 0;
                    if (function_like) {
                        long close = matching_paren(text, length, j);
                        if (close > 0 && (size_t)(close - (long)name_start) < MAX_SIGNATURE)
                            sig_length = build_signature(text, name_start, (size_t)close, signature, MAX_SIGNATURE);
                    }
                    add_symbol(symbols, text + name_start, (int)(j - name_start), CODE_SYMBOL_MACRO, origin,
                               sig_length > 0 ? signature : NULL, sig_length, function_like);
                }
            }
            while (j < length) {
                if (text[j] == '\n') {
                    size_t back = j;
                    if (back > 0 && text[back - 1] == '\r') back--;
                    if (back > 0 && text[back - 1] == '\\') { j++; continue; }
                    break;
                }
                j++;
            }
            i = j;
            statement_start = -1;
            previous = 0;
            continue;
        }
        line_start = 0;
        if (c == '/' && i + 1 < length && text[i + 1] == '/') {
            while (i < length && text[i] != '\n') i++;
            continue;
        }
        if (c == '/' && i + 1 < length && text[i + 1] == '*') {
            i += 2;
            while (i + 1 < length && !(text[i] == '*' && text[i + 1] == '/')) {
                if (text[i] == '\n') line_start = 0;
                i++;
            }
            i += 2;
            continue;
        }
        if (c == '"' || c == '\'') {
            i = skip_quoted(text, length, i, (char)c);
            if (c == '"' && extern_seen) extern_string = 1;
            previous = 3;
            continue;
        }
        if (is_ident_start(c)) {
            size_t start = i, next;
            int is_function = 0;
            while (i < length && is_ident_char((unsigned char)text[i])) i++;
            if (statement_start < 0) statement_start = (long)start;
            next = skip_blank(text, length, i);
            if (depth == 0 && is_scan_keyword(text, start, i - start, "typedef")) { typedef_mode = 1; last_start = -1; pointer_start = -1; previous = 1; continue; }
            if (is_scan_keyword(text, start, i - start, "extern")) { extern_seen = 1; previous = 1; continue; }
            if (is_scan_keyword(text, start, i - start, "struct") || is_scan_keyword(text, start, i - start, "union") ||
                is_scan_keyword(text, start, i - start, "enum") || is_scan_keyword(text, start, i - start, "class")) {
                pending_tag = 1;
                if (is_scan_keyword(text, start, i - start, "enum")) enum_pending = 1;
                previous = 1;
                continue;
            }
            extern_seen = extern_string = 0;
            if (pending_tag) {
                add_symbol(symbols, text + start, (int)(i - start), CODE_SYMBOL_TYPE, origin, NULL, 0, 0);
                pending_tag = 0;
                if (depth == 0 && paren == 0) { last_start = (long)start; last_length = (long)(i - start); }
                previous = 1;
                continue;
            }
            if (enum_depth >= 0 && depth == enum_depth && paren == 0 && expect_constant) {
                add_symbol(symbols, text + start, (int)(i - start), CODE_SYMBOL_CONSTANT, origin, NULL, 0, 0);
                expect_constant = 0;
                previous = 1;
                continue;
            }
            if (depth == 0 && paren == 0 && !typedef_mode && next < length && text[next] == '(' && (previous == 1 || previous == 2)) {
                long close = matching_paren(text, length, next);
                if (close > 0 && statement_start >= 0 && (size_t)close - (size_t)statement_start < 1500) {
                    size_t sig_length = build_signature(text, (size_t)statement_start, (size_t)close, signature, MAX_SIGNATURE);
                    add_symbol(symbols, text + start, (int)(i - start), CODE_SYMBOL_FUNCTION, origin, signature, sig_length, 1);
                    is_function = 1;
                }
            } else if (depth == 0 && paren == 0 && !typedef_mode && enum_depth < 0 && next < length &&
                       (text[next] == ';' || text[next] == '=' || text[next] == '[' || text[next] == ',') &&
                       (previous == 1 || previous == 2) && !code_syntax_is_keyword(text + start, (int)(i - start))) {
                add_symbol(symbols, text + start, (int)(i - start), CODE_SYMBOL_VARIABLE, origin, NULL, 0, 0);
            }
            (void)is_function;
            if (depth == 0 && paren == 0) { last_start = (long)start; last_length = (long)(i - start); }
            if (typedef_mode && depth == 0 && paren == 1 && previous == 2) { pointer_start = (long)start; pointer_length = (long)(i - start); }
            previous = 1;
            continue;
        }
        if (isdigit(c)) {
            while (i < length && (isalnum((unsigned char)text[i]) || text[i] == '.' || text[i] == '_')) i++;
            previous = 3;
            continue;
        }
        extern_seen = extern_seen && (c == '"');
        if (c != '{') extern_string = 0;
        if (c == '{') {
            if (extern_string) {
                if (stack_size < 256) transparent[stack_size++] = 1;
                extern_string = extern_seen = 0;
            } else {
                if (stack_size < 256) transparent[stack_size++] = 0;
                depth++;
                if (enum_pending) { enum_depth = depth; expect_constant = 1; enum_pending = 0; }
                if (depth == 1 && !typedef_mode) statement_start = -1;
            }
            pending_tag = 0;
            previous = 3;
            i++;
            continue;
        }
        if (c == '}') {
            if (stack_size > 0) {
                stack_size--;
                if (!transparent[stack_size]) {
                    if (depth > 0) depth--;
                    if (enum_depth >= 0 && depth < enum_depth) enum_depth = -1;
                    if (depth == 0 && !typedef_mode) {
                        statement_start = -1;
                        last_start = -1;
                    }
                }
            }
            previous = 3;
            i++;
            continue;
        }
        if (c == '(') { paren++; previous = 3; i++; continue; }
        if (c == ')') { if (paren > 0) paren--; previous = 3; i++; continue; }
        if (c == ';') {
            if (depth == 0 && paren == 0 && typedef_mode) {
                if (pointer_start >= 0) add_symbol(symbols, text + pointer_start, (int)pointer_length, CODE_SYMBOL_TYPE, origin, NULL, 0, 0);
                else if (last_start >= 0) add_symbol(symbols, text + last_start, (int)last_length, CODE_SYMBOL_TYPE, origin, NULL, 0, 0);
            }
            if (depth == 0 && paren == 0) {
                typedef_mode = 0;
                statement_start = -1;
                last_start = pointer_start = -1;
                enum_pending = 0;
            }
            pending_tag = 0;
            previous = 0;
            i++;
            continue;
        }
        if (c == ',') {
            if (enum_depth >= 0 && depth == enum_depth && paren == 0) expect_constant = 1;
            previous = 3;
            i++;
            continue;
        }
        previous = (c == '*' || c == '&') ? 2 : 3;
        i++;
    }
    (void)transparent;
}

static int is_all_caps(const char *text, int start, int end) {
    int letters = 0;
    for (int i = start; i < end; i++) {
        if (islower((unsigned char)text[i])) return 0;
        if (isupper((unsigned char)text[i])) letters++;
    }
    return letters >= 2 || (letters == 1 && end - start >= 2);
}

static void paint_comment(const char *text, int start, int end, unsigned char *rgb) {
    static const char *const notes[] = { "TODO", "FIXME", "NOTE", "BUG", "HACK", "XXX", "WARNING" };
    if (rgb == NULL) return;
    paint(rgb, start, end, COLOR_COMMENT);
    for (int i = start; i < end;) {
        if ((text[i] == '@' || text[i] == '\\') && i + 1 < end && isalpha((unsigned char)text[i + 1])) {
            int j = i + 1;
            while (j < end && isalpha((unsigned char)text[j])) j++;
            paint(rgb, i, j, COLOR_DOC_TAG);
            i = j;
            continue;
        }
        if (isupper((unsigned char)text[i]) && (i == start || !is_ident_char((unsigned char)text[i - 1]))) {
            int j = i;
            while (j < end && isupper((unsigned char)text[j])) j++;
            if (!(j < end && is_ident_char((unsigned char)text[j])) && word_in(notes, COUNT_OF(notes), text + i, j - i)) paint(rgb, i, j, COLOR_NOTE);
            i = j > i ? j : i + 1;
            continue;
        }
        i++;
    }
}

static void paint_string_parts(const char *text, int start, int end, unsigned char *rgb) {
    for (int i = start + 1; i < end; i++) {
        if (text[i] == '\\' && i + 1 < end) {
            int stop = i + 2;
            if (text[i + 1] == 'x') while (stop < end && isxdigit((unsigned char)text[stop])) stop++;
            else if (text[i + 1] >= '0' && text[i + 1] <= '7') while (stop < end && stop < i + 4 && text[stop] >= '0' && text[stop] <= '7') stop++;
            paint(rgb, i, stop, COLOR_ESCAPE);
            i = stop - 1;
        } else if (text[i] == '%') {
            int stop = i + 1;
            if (stop < end && text[stop] == '%') { paint(rgb, i, stop + 1, COLOR_FORMAT); i = stop; continue; }
            while (stop < end && strchr("-+ #0123456789.*lhzjtLqI", text[stop])) stop++;
            if (stop < end && strchr("diouxXeEfFgGaAcspn", text[stop])) {
                paint(rgb, i, stop + 1, COLOR_FORMAT);
                i = stop;
            }
        }
    }
}

static const unsigned char *symbol_color(const code_symbol_t *symbol) {
    switch (symbol->kind) {
        case CODE_SYMBOL_FUNCTION: return COLOR_FUNCTION;
        case CODE_SYMBOL_TYPE: return COLOR_TYPE;
        case CODE_SYMBOL_MACRO: return COLOR_MACRO;
        case CODE_SYMBOL_CONSTANT: return COLOR_CONSTANT;
        default: return NULL;
    }
}

int code_syntax_colorize(const char *text, int length, unsigned char *rgb, int state_in,
                         const code_symbols_t *document, const code_symbols_t *headers) {
    int in_block = (state_in & CODE_STATE_BLOCK_COMMENT) != 0;
    int in_macro = (state_in & CODE_STATE_MACRO_CONTINUED) != 0;
    int first = 0, after_member = 0, after_tag = 0;
    int end_length = length;
    paint(rgb, 0, length, COLOR_TEXT);
    while (first < length && isspace((unsigned char)text[first])) first++;
    if (!in_block && !in_macro && first < length && text[first] == '#') {
        int i = first + 1;
        int word_start;
        while (i < length && isspace((unsigned char)text[i])) i++;
        word_start = i;
        while (i < length && isalpha((unsigned char)text[i])) i++;
        paint(rgb, first, i, COLOR_DIRECTIVE);
        in_macro = 1;
        while (i < length && isspace((unsigned char)text[i])) i++;
        if (i < length && (text[i] == '<' || text[i] == '"') && i - word_start >= 0 && length - word_start >= 7 && strncmp(text + word_start, "include", 7) == 0) {
            char close = text[i] == '<' ? '>' : '"';
            int stop = i + 1;
            while (stop < length && text[stop] != close) stop++;
            if (stop < length) stop++;
            paint(rgb, i, stop, COLOR_INCLUDE);
            i = stop;
        } else if (i < length && is_ident_start((unsigned char)text[i]) && length - word_start >= 5 &&
                   (strncmp(text + word_start, "define", 6) == 0 || strncmp(text + word_start, "undef", 5) == 0 ||
                    strncmp(text + word_start, "ifdef", 5) == 0 || strncmp(text + word_start, "ifndef", 6) == 0)) {
            int stop = i;
            while (stop < length && is_ident_char((unsigned char)text[stop])) stop++;
            paint(rgb, i, stop, COLOR_MACRO);
            i = stop;
        }
        first = i;
    }
    for (int i = first; i < length;) {
        if (in_block) {
            int start = i;
            while (i + 1 < length && !(text[i] == '*' && text[i + 1] == '/')) i++;
            if (i + 1 < length) { i += 2; in_block = 0; } else i = length;
            paint_comment(text, start, i, rgb);
            continue;
        }
        if (i + 1 < length && text[i] == '/' && text[i + 1] == '/') {
            paint_comment(text, i, length, rgb);
            break;
        }
        if (i + 1 < length && text[i] == '/' && text[i + 1] == '*') {
            int start = i;
            i += 2;
            while (i + 1 < length && !(text[i] == '*' && text[i + 1] == '/')) i++;
            if (i + 1 < length) i += 2; else { i = length; in_block = 1; }
            paint_comment(text, start, i, rgb);
            continue;
        }
        if (text[i] == '"' || text[i] == '\'') {
            int start = i;
            char quote = text[i++];
            while (i < length) {
                if (text[i] == '\\' && i + 1 < length) { i += 2; continue; }
                if (text[i++] == quote) break;
            }
            if (rgb != NULL) { paint(rgb, start, i, COLOR_STRING); paint_string_parts(text, start, i, rgb); }
            after_member = after_tag = 0;
            continue;
        }
        if (is_ident_start((unsigned char)text[i])) {
            int start = i++, next;
            const unsigned char *color = NULL;
            const code_symbol_t *symbol;
            int is_call;
            while (i < length && is_ident_char((unsigned char)text[i])) i++;
            next = i;
            while (next < length && isspace((unsigned char)text[next])) next++;
            is_call = next < length && text[next] == '(';
            if (rgb != NULL) {
                if (after_member) color = is_call ? COLOR_FUNCTION : COLOR_MEMBER;
                else if (word_in(g_control_words, COUNT_OF(g_control_words), text + start, i - start)) color = COLOR_CONTROL;
                else if (word_in(g_keyword_words, COUNT_OF(g_keyword_words), text + start, i - start)) color = COLOR_KEYWORD;
                else if (after_tag) color = COLOR_TYPE;
                else if (word_in(g_type_words, COUNT_OF(g_type_words), text + start, i - start) || (i - start > 2 && text[i - 2] == '_' && text[i - 1] == 't')) color = COLOR_TYPE;
                else if ((symbol = code_symbols_find(document, text + start, i - start)) != NULL && symbol_color(symbol) != NULL) color = symbol_color(symbol);
                else if ((symbol = code_symbols_find(headers, text + start, i - start)) != NULL && symbol_color(symbol) != NULL) color = symbol_color(symbol);
                else if (is_call) color = COLOR_FUNCTION;
                else if (i - start == 4 && memcmp(text + start, "NULL", 4) == 0) color = COLOR_KEYWORD;
                else if (is_all_caps(text, start, i)) color = COLOR_CONSTANT;
                else if (isupper((unsigned char)text[start])) color = COLOR_TYPE;
                if (color != NULL) paint(rgb, start, i, color);
            }
            after_tag = (i - start == 6 && memcmp(text + start, "struct", 6) == 0) || (i - start == 4 && (memcmp(text + start, "enum", 4) == 0)) ||
                        (i - start == 5 && (memcmp(text + start, "union", 5) == 0 || memcmp(text + start, "class", 5) == 0));
            after_member = 0;
            continue;
        }
        if (isdigit((unsigned char)text[i]) || (text[i] == '.' && i + 1 < length && isdigit((unsigned char)text[i + 1]))) {
            int start = i++;
            int hex = text[start] == '0' && start + 1 < length && (text[start + 1] == 'x' || text[start + 1] == 'X');
            while (i < length && (isalnum((unsigned char)text[i]) || text[i] == '.' || text[i] == '_' || text[i] == '\'' ||
                   ((text[i] == '+' || text[i] == '-') && (text[i - 1] == 'e' || text[i - 1] == 'E') && !hex))) i++;
            paint(rgb, start, i, COLOR_NUMBER);
            after_member = after_tag = 0;
            continue;
        }
        if (text[i] == '.' || (text[i] == '-' && i + 1 < length && text[i + 1] == '>') || (text[i] == ':' && i + 1 < length && text[i + 1] == ':')) {
            int step = text[i] == '.' ? 1 : 2;
            paint(rgb, i, i + step, COLOR_PUNCT);
            after_member = 1;
            after_tag = 0;
            i += step;
            continue;
        }
        if (!isspace((unsigned char)text[i])) {
            if (strchr("{}()[];,", text[i])) paint(rgb, i, i + 1, COLOR_PUNCT);
            else if (strchr("+-*/%=<>!&|^~?:", text[i])) paint(rgb, i, i + 1, COLOR_OPERATOR);
            after_member = after_tag = 0;
        }
        i++;
    }
    while (end_length > 0 && (text[end_length - 1] == '\r' || text[end_length - 1] == ' ' || text[end_length - 1] == '\t')) end_length--;
    return (in_block ? CODE_STATE_BLOCK_COMMENT : 0) |
           ((in_macro && end_length > 0 && text[end_length - 1] == '\\') ? CODE_STATE_MACRO_CONTINUED : 0);
}
