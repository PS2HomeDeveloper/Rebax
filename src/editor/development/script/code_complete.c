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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "editor/development/script/code_complete.h"
#include "filesystem/rebax_fs.h"
#include "filesystem/rebax_paths.h"
#include "project/current_project.h"

#define MAX_ROOTS 12
#define MAX_PATH_TEXT 1100
#define MAX_HEADER_FILES 160
#define MAX_HEADER_BYTES (3 * 1024 * 1024)
#define MAX_ONE_HEADER (700 * 1024)
#define MAX_INCLUDE_NAMES 600
#define SCORE_KEEP 80

typedef struct { const char *name; const char *signature; unsigned char kind; } builtin_t;
typedef struct { const char *trigger; const char *detail; const char *body; } snippet_t;

static const builtin_t g_builtins[] = {
    { "rebax_init", "int rebax_init(void)", CODE_CANDIDATE_FUNCTION },
    { "rebax_begin_frame", "int rebax_begin_frame(void)", CODE_CANDIDATE_FUNCTION },
    { "rebax_end_frame", "void rebax_end_frame(void)", CODE_CANDIDATE_FUNCTION },
    { "rebax_shutdown", "void rebax_shutdown(void)", CODE_CANDIDATE_FUNCTION },
    { "rebax_quit", "void rebax_quit(void)", CODE_CANDIDATE_FUNCTION },
    { "rebax_log", "void rebax_log(const char *message)", CODE_CANDIDATE_FUNCTION },
    { "rebax_delta_time", "float rebax_delta_time(void)", CODE_CANDIDATE_FUNCTION },
    { "scene_load", "int scene_load(const char *scene_name)", CODE_CANDIDATE_FUNCTION },
    { "scene_reload", "void scene_reload(void)", CODE_CANDIDATE_FUNCTION },
    { "scene_update", "void scene_update(float delta_time)", CODE_CANDIDATE_FUNCTION },
    { "scene_draw", "void scene_draw(void)", CODE_CANDIDATE_FUNCTION },
    { "scene_unload", "void scene_unload(void)", CODE_CANDIDATE_FUNCTION },
    { "scene_play", "int scene_play(const char *scene_name)", CODE_CANDIDATE_FUNCTION },
    { "scene_run", "void scene_run(void)", CODE_CANDIDATE_FUNCTION },
    { "scene_current", "const char *scene_current(void)", CODE_CANDIDATE_FUNCTION },
    { "rebax_key_down", "int rebax_key_down(int key)", CODE_CANDIDATE_FUNCTION },
    { "rebax_key_pressed", "int rebax_key_pressed(int key)", CODE_CANDIDATE_FUNCTION },
    { "rebax_image_load", "rebax_image_t *rebax_image_load(const char *asset_path)", CODE_CANDIDATE_FUNCTION },
    { "rebax_image_free", "void rebax_image_free(rebax_image_t *image)", CODE_CANDIDATE_FUNCTION },
    { "rebax_image_draw", "int rebax_image_draw(rebax_image_t *image, float x, float y, float width, float height)", CODE_CANDIDATE_FUNCTION },
    { "rebax_image_t", "Rebax image handle", CODE_CANDIDATE_TYPE },
    { "printf", "int printf(const char *format, ...)", CODE_CANDIDATE_FUNCTION },
    { "fprintf", "int fprintf(FILE *stream, const char *format, ...)", CODE_CANDIDATE_FUNCTION },
    { "snprintf", "int snprintf(char *buffer, size_t size, const char *format, ...)", CODE_CANDIDATE_FUNCTION },
    { "sprintf", "int sprintf(char *buffer, const char *format, ...)", CODE_CANDIDATE_FUNCTION },
    { "scanf", "int scanf(const char *format, ...)", CODE_CANDIDATE_FUNCTION },
    { "sscanf", "int sscanf(const char *text, const char *format, ...)", CODE_CANDIDATE_FUNCTION },
    { "puts", "int puts(const char *text)", CODE_CANDIDATE_FUNCTION },
    { "putchar", "int putchar(int character)", CODE_CANDIDATE_FUNCTION },
    { "getchar", "int getchar(void)", CODE_CANDIDATE_FUNCTION },
    { "fopen", "FILE *fopen(const char *path, const char *mode)", CODE_CANDIDATE_FUNCTION },
    { "fclose", "int fclose(FILE *stream)", CODE_CANDIDATE_FUNCTION },
    { "fread", "size_t fread(void *buffer, size_t size, size_t count, FILE *stream)", CODE_CANDIDATE_FUNCTION },
    { "fwrite", "size_t fwrite(const void *buffer, size_t size, size_t count, FILE *stream)", CODE_CANDIDATE_FUNCTION },
    { "fgets", "char *fgets(char *buffer, int size, FILE *stream)", CODE_CANDIDATE_FUNCTION },
    { "fputs", "int fputs(const char *text, FILE *stream)", CODE_CANDIDATE_FUNCTION },
    { "fseek", "int fseek(FILE *stream, long offset, int origin)", CODE_CANDIDATE_FUNCTION },
    { "ftell", "long ftell(FILE *stream)", CODE_CANDIDATE_FUNCTION },
    { "rewind", "void rewind(FILE *stream)", CODE_CANDIDATE_FUNCTION },
    { "remove", "int remove(const char *path)", CODE_CANDIDATE_FUNCTION },
    { "malloc", "void *malloc(size_t size)", CODE_CANDIDATE_FUNCTION },
    { "calloc", "void *calloc(size_t count, size_t size)", CODE_CANDIDATE_FUNCTION },
    { "realloc", "void *realloc(void *pointer, size_t size)", CODE_CANDIDATE_FUNCTION },
    { "free", "void free(void *pointer)", CODE_CANDIDATE_FUNCTION },
    { "memcpy", "void *memcpy(void *destination, const void *source, size_t count)", CODE_CANDIDATE_FUNCTION },
    { "memmove", "void *memmove(void *destination, const void *source, size_t count)", CODE_CANDIDATE_FUNCTION },
    { "memset", "void *memset(void *destination, int value, size_t count)", CODE_CANDIDATE_FUNCTION },
    { "memcmp", "int memcmp(const void *a, const void *b, size_t count)", CODE_CANDIDATE_FUNCTION },
    { "strlen", "size_t strlen(const char *text)", CODE_CANDIDATE_FUNCTION },
    { "strcpy", "char *strcpy(char *destination, const char *source)", CODE_CANDIDATE_FUNCTION },
    { "strncpy", "char *strncpy(char *destination, const char *source, size_t count)", CODE_CANDIDATE_FUNCTION },
    { "strcat", "char *strcat(char *destination, const char *source)", CODE_CANDIDATE_FUNCTION },
    { "strncat", "char *strncat(char *destination, const char *source, size_t count)", CODE_CANDIDATE_FUNCTION },
    { "strcmp", "int strcmp(const char *a, const char *b)", CODE_CANDIDATE_FUNCTION },
    { "strncmp", "int strncmp(const char *a, const char *b, size_t count)", CODE_CANDIDATE_FUNCTION },
    { "strchr", "char *strchr(const char *text, int character)", CODE_CANDIDATE_FUNCTION },
    { "strrchr", "char *strrchr(const char *text, int character)", CODE_CANDIDATE_FUNCTION },
    { "strstr", "char *strstr(const char *text, const char *needle)", CODE_CANDIDATE_FUNCTION },
    { "strdup", "char *strdup(const char *text)", CODE_CANDIDATE_FUNCTION },
    { "atoi", "int atoi(const char *text)", CODE_CANDIDATE_FUNCTION },
    { "atof", "double atof(const char *text)", CODE_CANDIDATE_FUNCTION },
    { "strtol", "long strtol(const char *text, char **end, int base)", CODE_CANDIDATE_FUNCTION },
    { "strtod", "double strtod(const char *text, char **end)", CODE_CANDIDATE_FUNCTION },
    { "abs", "int abs(int value)", CODE_CANDIDATE_FUNCTION },
    { "rand", "int rand(void)", CODE_CANDIDATE_FUNCTION },
    { "srand", "void srand(unsigned seed)", CODE_CANDIDATE_FUNCTION },
    { "qsort", "void qsort(void *base, size_t count, size_t size, int (*compare)(const void *, const void *))", CODE_CANDIDATE_FUNCTION },
    { "exit", "void exit(int status)", CODE_CANDIDATE_FUNCTION },
    { "time", "time_t time(time_t *out)", CODE_CANDIDATE_FUNCTION },
    { "clock", "clock_t clock(void)", CODE_CANDIDATE_FUNCTION },
    { "sqrtf", "float sqrtf(float x)", CODE_CANDIDATE_FUNCTION },
    { "sinf", "float sinf(float x)", CODE_CANDIDATE_FUNCTION },
    { "cosf", "float cosf(float x)", CODE_CANDIDATE_FUNCTION },
    { "tanf", "float tanf(float x)", CODE_CANDIDATE_FUNCTION },
    { "atan2f", "float atan2f(float y, float x)", CODE_CANDIDATE_FUNCTION },
    { "floorf", "float floorf(float x)", CODE_CANDIDATE_FUNCTION },
    { "ceilf", "float ceilf(float x)", CODE_CANDIDATE_FUNCTION },
    { "fabsf", "float fabsf(float x)", CODE_CANDIDATE_FUNCTION },
    { "powf", "float powf(float base, float exponent)", CODE_CANDIDATE_FUNCTION },
    { "fmodf", "float fmodf(float x, float y)", CODE_CANDIDATE_FUNCTION },
    { "isalpha", "int isalpha(int c)", CODE_CANDIDATE_FUNCTION },
    { "isdigit", "int isdigit(int c)", CODE_CANDIDATE_FUNCTION },
    { "isspace", "int isspace(int c)", CODE_CANDIDATE_FUNCTION },
    { "toupper", "int toupper(int c)", CODE_CANDIDATE_FUNCTION },
    { "tolower", "int tolower(int c)", CODE_CANDIDATE_FUNCTION },
    { "assert", "void assert(int condition)", CODE_CANDIDATE_MACRO },
    { "NULL", "null pointer constant", CODE_CANDIDATE_MACRO },
    { "EOF", "end of file marker", CODE_CANDIDATE_MACRO },
    { "INT_MAX", "largest int", CODE_CANDIDATE_MACRO },
    { "UINT_MAX", "largest unsigned int", CODE_CANDIDATE_MACRO },
    { "RAND_MAX", "largest rand() result", CODE_CANDIDATE_MACRO },
    { "stdin", "standard input", CODE_CANDIDATE_VARIABLE },
    { "stdout", "standard output", CODE_CANDIDATE_VARIABLE },
    { "stderr", "standard error", CODE_CANDIDATE_VARIABLE },
    { "bool", "stdbool type", CODE_CANDIDATE_TYPE },
    { "size_t", "unsigned size type", CODE_CANDIDATE_TYPE },
    { "uint8_t", "unsigned 8-bit integer", CODE_CANDIDATE_TYPE },
    { "uint16_t", "unsigned 16-bit integer", CODE_CANDIDATE_TYPE },
    { "uint32_t", "unsigned 32-bit integer", CODE_CANDIDATE_TYPE },
    { "uint64_t", "unsigned 64-bit integer", CODE_CANDIDATE_TYPE },
    { "int8_t", "signed 8-bit integer", CODE_CANDIDATE_TYPE },
    { "int16_t", "signed 16-bit integer", CODE_CANDIDATE_TYPE },
    { "int32_t", "signed 32-bit integer", CODE_CANDIDATE_TYPE },
    { "int64_t", "signed 64-bit integer", CODE_CANDIDATE_TYPE },
    { "FILE", "file stream", CODE_CANDIDATE_TYPE }
};

static const snippet_t g_snippets[] = {
    { "for", "for loop", "for (int i = 0; i < n; i++) {\n    $0\n}" },
    { "while", "while loop", "while ($0) {\n    \n}" },
    { "if", "if block", "if ($0) {\n    \n}" },
    { "ifelse", "if / else block", "if ($0) {\n    \n} else {\n    \n}" },
    { "switch", "switch block", "switch ($0) {\n    case 0:\n        break;\n    default:\n        break;\n}" },
    { "do", "do / while loop", "do {\n    $0\n} while (0);" },
    { "main", "main function", "int main(void) {\n    $0\n    return 0;\n}" },
    { "func", "function", "void name($0) {\n    \n}" },
    { "struct", "struct", "struct name {\n    $0\n};" },
    { "typedef", "typedef struct", "typedef struct {\n    $0\n} name_t;" },
    { "enum", "enum", "enum name {\n    $0\n};" },
    { "include", "#include line", "#include <$0>" },
    { "guard", "header guard", "#ifndef NAME_H\n#define NAME_H\n\n$0\n\n#endif" },
    { "rebaxloop", "Rebax game loop", "if (!rebax_init()) return 1;\nwhile (rebax_begin_frame()) {\n    $0\n    rebax_end_frame();\n}\nrebax_shutdown();" }
};

static code_symbols_t g_headers;
static int g_headers_ready = 0;
static unsigned g_include_hash = 0;
static char g_roots[MAX_ROOTS][MAX_PATH_TEXT];
static int g_root_count = 0;
static char g_visited[MAX_HEADER_FILES][MAX_PATH_TEXT];
static int g_visited_count = 0;
static size_t g_header_bytes = 0;
static char (*g_include_names)[72] = NULL;
static int g_include_name_count = 0;

static void add_root(const char *path) {
    if (g_root_count >= MAX_ROOTS || path == NULL || path[0] == '\0' || !rebax_fs_is_dir(path)) return;
    for (int i = 0; i < g_root_count; i++) if (strcmp(g_roots[i], path) == 0) return;
    snprintf(g_roots[g_root_count++], MAX_PATH_TEXT, "%s", path);
}

typedef struct { char first[MAX_PATH_TEXT]; int found; } first_dir_t;

static void pick_first_sdk(const char *name, int is_dir, void *user) {
    first_dir_t *state = (first_dir_t *)user;
    char probe[MAX_PATH_TEXT];
    if (!is_dir || state->found) return;
    snprintf(probe, sizeof(probe), "%s/%s/rebax/include", rebax_sdks_dir(), name);
    if (!rebax_fs_is_dir(probe)) snprintf(probe, sizeof(probe), "%s/%s/graphics/include", rebax_sdks_dir(), name);
    if (!rebax_fs_is_dir(probe)) return;
    snprintf(state->first, sizeof(state->first), "%s/%s", rebax_sdks_dir(), name);
    state->found = 1;
}

static void add_include_name(const char *name, int is_dir) {
    char text[72];
    size_t n = strlen(name);
    if (n == 0 || n > 60) return;
    if (!is_dir) {
        const char *dot = strrchr(name, '.');
        if (dot == NULL || !(strcmp(dot, ".h") == 0 || strcmp(dot, ".hpp") == 0 || strcmp(dot, ".hh") == 0)) return;
    }
    if (g_include_names == NULL) g_include_names = (char (*)[72])calloc(MAX_INCLUDE_NAMES, 72);
    if (g_include_names == NULL || g_include_name_count >= MAX_INCLUDE_NAMES) return;
    snprintf(text, sizeof(text), "%s%s", name, is_dir ? "/" : "");
    for (int i = 0; i < g_include_name_count; i++) if (strcmp(g_include_names[i], text) == 0) return;
    memcpy(g_include_names[g_include_name_count++], text, sizeof(text));
}

static void list_root_names(const char *name, int is_dir, void *user) {
    (void)user;
    add_include_name(name, is_dir);
}

static int already_visited(const char *path) {
    for (int i = 0; i < g_visited_count; i++) if (strcmp(g_visited[i], path) == 0) return 1;
    return 0;
}

static void parse_includes_in(const char *text, size_t length, const char *from_dir, int depth);

static void parse_header_file(const char *path, int depth) {
    FILE *file;
    long size;
    char *data;
    if (depth > 3 || g_visited_count >= MAX_HEADER_FILES || already_visited(path)) return;
    snprintf(g_visited[g_visited_count++], MAX_PATH_TEXT, "%s", path);
    file = fopen(path, "rb");
    if (file == NULL) return;
    fseek(file, 0, SEEK_END);
    size = ftell(file);
    fseek(file, 0, SEEK_SET);
    if (size <= 0 || size > MAX_ONE_HEADER || g_header_bytes + (size_t)size > MAX_HEADER_BYTES) { fclose(file); return; }
    data = (char *)malloc((size_t)size + 1);
    if (data == NULL) { fclose(file); return; }
    if (fread(data, 1, (size_t)size, file) != (size_t)size) { free(data); fclose(file); return; }
    fclose(file);
    data[size] = '\0';
    g_header_bytes += (size_t)size;
    code_symbols_scan(&g_headers, data, (size_t)size, 1);
    {
        char dir[MAX_PATH_TEXT];
        char *slash;
        snprintf(dir, sizeof(dir), "%s", path);
        slash = strrchr(dir, '/');
        if (slash == NULL) slash = strrchr(dir, '\\');
        if (slash != NULL) *slash = '\0';
        parse_includes_in(data, (size_t)size, dir, depth + 1);
    }
    free(data);
}

static void resolve_include(const char *name, int quoted, const char *from_dir, int depth) {
    char path[MAX_PATH_TEXT];
    if (quoted && from_dir != NULL && from_dir[0] != '\0') {
        snprintf(path, sizeof(path), "%s/%s", from_dir, name);
        if (rebax_fs_exists(path) && !rebax_fs_is_dir(path)) { parse_header_file(path, depth); return; }
    }
    for (int i = 0; i < g_root_count; i++) {
        snprintf(path, sizeof(path), "%s/%s", g_roots[i], name);
        if (rebax_fs_exists(path) && !rebax_fs_is_dir(path)) { parse_header_file(path, depth); return; }
    }
}

static void parse_includes_in(const char *text, size_t length, const char *from_dir, int depth) {
    size_t i = 0;
    while (i < length) {
        size_t line_end = i;
        size_t j = i;
        while (line_end < length && text[line_end] != '\n') line_end++;
        while (j < line_end && (text[j] == ' ' || text[j] == '\t')) j++;
        if (j < line_end && text[j] == '#') {
            j++;
            while (j < line_end && (text[j] == ' ' || text[j] == '\t')) j++;
            if (line_end - j > 7 && strncmp(text + j, "include", 7) == 0) {
                j += 7;
                while (j < line_end && (text[j] == ' ' || text[j] == '\t')) j++;
                if (j < line_end && (text[j] == '<' || text[j] == '"')) {
                    char close = text[j] == '<' ? '>' : '"';
                    int quoted = text[j] == '"';
                    size_t k = j + 1;
                    while (k < line_end && text[k] != close) k++;
                    if (k < line_end && k - j - 1 < 200) {
                        char name[208];
                        memcpy(name, text + j + 1, k - j - 1);
                        name[k - j - 1] = '\0';
                        resolve_include(name, quoted, from_dir, depth);
                    }
                }
            }
        }
        i = line_end + 1;
    }
}

static unsigned include_signature(const char *text, size_t length) {
    unsigned hash = 5381u;
    size_t i = 0;
    while (i < length) {
        size_t line_end = i;
        size_t j = i;
        while (line_end < length && text[line_end] != '\n') line_end++;
        while (j < line_end && (text[j] == ' ' || text[j] == '\t')) j++;
        if (j < line_end && text[j] == '#') {
            j++;
            while (j < line_end && (text[j] == ' ' || text[j] == '\t')) j++;
            if (line_end - j > 7 && strncmp(text + j, "include", 7) == 0)
                for (size_t k = j; k < line_end; k++) hash = hash * 33u + (unsigned char)text[k];
        }
        i = line_end + 1;
    }
    return hash;
}

void code_complete_refresh_headers(const char *text, size_t length, const char *document_path) {
    unsigned hash = include_signature(text, length);
    char document_dir[MAX_PATH_TEXT];
    const char *project = current_project_get_path();
    first_dir_t sdk;
    if (g_headers_ready && hash == g_include_hash) return;
    g_include_hash = hash;
    if (!g_headers_ready) { code_symbols_init(&g_headers); g_headers_ready = 1; }
    code_symbols_clear(&g_headers);
    g_visited_count = 0;
    g_header_bytes = 0;
    g_root_count = 0;
    g_include_name_count = 0;
    document_dir[0] = '\0';
    if (document_path != NULL && document_path[0] != '\0') {
        char *slash;
        snprintf(document_dir, sizeof(document_dir), "%s", document_path);
        slash = strrchr(document_dir, '/');
        if (slash == NULL) slash = strrchr(document_dir, '\\');
        if (slash != NULL) *slash = '\0'; else document_dir[0] = '\0';
    }
    add_root(document_dir);
    if (project != NULL && project[0] != '\0') {
        char source[MAX_PATH_TEXT];
        snprintf(source, sizeof(source), "%s/source", project);
        add_root(source);
    }
    memset(&sdk, 0, sizeof(sdk));
    if (rebax_sdks_dir() != NULL) rebax_fs_list_dir(rebax_sdks_dir(), pick_first_sdk, &sdk);
    if (sdk.found) {
        char path[MAX_PATH_TEXT];
        snprintf(path, sizeof(path), "%s/rebax/include", sdk.first); add_root(path);
        snprintf(path, sizeof(path), "%s/rebax/api/include", sdk.first); add_root(path);
        snprintf(path, sizeof(path), "%s/standard/include", sdk.first); add_root(path);
        snprintf(path, sizeof(path), "%s/graphics/include", sdk.first); add_root(path);
        snprintf(path, sizeof(path), "%s/graphics/include/SDL2", sdk.first); add_root(path);
    }
    for (int i = 0; i < g_root_count; i++) rebax_fs_list_dir(g_roots[i], list_root_names, NULL);
    resolve_include("rebax.h", 0, document_dir, 0);
    parse_includes_in(text, length, document_dir, 0);
    code_symbols_finish(&g_headers);
}

const code_symbols_t *code_complete_headers(void) { return g_headers_ready ? &g_headers : NULL; }

void code_complete_shutdown(void) {
    if (g_headers_ready) code_symbols_free(&g_headers);
    g_headers_ready = 0;
    g_include_hash = 0;
    free(g_include_names);
    g_include_names = NULL;
    g_include_name_count = 0;
}

typedef struct { code_candidate_t item; int score; } scored_t;

static int match_score(const char *label, const char *prefix, int prefix_length) {
    int label_length = (int)strlen(label);
    if (label_length < prefix_length) return -1;
    if (strncmp(label, prefix, (size_t)prefix_length) == 0) return label_length == prefix_length ? -1 : 100;
    {
        int ok = 1;
        for (int i = 0; i < prefix_length; i++) if (tolower((unsigned char)label[i]) != tolower((unsigned char)prefix[i])) { ok = 0; break; }
        if (ok) return label_length == prefix_length ? -1 : 90;
    }
    if (prefix_length >= 2) {
        for (int i = 1; i + prefix_length <= label_length; i++) {
            int ok = 1;
            for (int j = 0; j < prefix_length; j++) if (tolower((unsigned char)label[i + j]) != tolower((unsigned char)prefix[j])) { ok = 0; break; }
            if (ok) return (label[i - 1] == '_' || (islower((unsigned char)label[i - 1]) && isupper((unsigned char)label[i]))) ? 70 : 50;
        }
    }
    return -1;
}

static void offer(scored_t *list, int *count, int max, const char *label, const char *detail, const char *insert,
                  int kind, int bonus, const char *prefix, int prefix_length) {
    int score = match_score(label, prefix, prefix_length);
    scored_t entry;
    if (score < 0) return;
    score += bonus - (int)strlen(label) / 6;
    for (int i = 0; i < *count; i++) {
        if (strcmp(list[i].item.label, label) == 0) {
            if (score > list[i].score) {
                list[i].score = score;
                snprintf(list[i].item.detail, sizeof(list[i].item.detail), "%s", detail != NULL ? detail : "");
                list[i].item.kind = (unsigned char)kind;
                snprintf(list[i].item.insert, sizeof(list[i].item.insert), "%s", insert != NULL ? insert : label);
            }
            return;
        }
    }
    memset(&entry, 0, sizeof(entry));
    snprintf(entry.item.label, sizeof(entry.item.label), "%s", label);
    snprintf(entry.item.detail, sizeof(entry.item.detail), "%s", detail != NULL ? detail : "");
    snprintf(entry.item.insert, sizeof(entry.item.insert), "%s", insert != NULL ? insert : label);
    entry.item.kind = (unsigned char)kind;
    entry.score = score;
    if (*count < max) { list[(*count)++] = entry; return; }
    {
        int worst = 0;
        for (int i = 1; i < *count; i++) if (list[i].score < list[worst].score) worst = i;
        if (entry.score > list[worst].score) list[worst] = entry;
    }
}

static int kind_from_symbol(int symbol_kind) {
    switch (symbol_kind) {
        case CODE_SYMBOL_FUNCTION: return CODE_CANDIDATE_FUNCTION;
        case CODE_SYMBOL_TYPE: return CODE_CANDIDATE_TYPE;
        case CODE_SYMBOL_MACRO: return CODE_CANDIDATE_MACRO;
        case CODE_SYMBOL_CONSTANT: return CODE_CANDIDATE_CONSTANT;
        default: return CODE_CANDIDATE_VARIABLE;
    }
}

static void offer_symbols(scored_t *list, int *count, int max, const code_symbols_t *symbols, int bonus,
                          const char *prefix, int prefix_length) {
    if (symbols == NULL) return;
    for (int i = 0; i < symbols->count; i++) {
        const code_symbol_t *item = &symbols->items[i];
        const char *name = code_symbol_name(symbols, item);
        const char *signature = code_symbol_signature(symbols, item);
        offer(list, count, max, name, signature, name, kind_from_symbol(item->kind), bonus, prefix, prefix_length);
    }
}

static int compare_scored(const void *a, const void *b) {
    const scored_t *x = (const scored_t *)a, *y = (const scored_t *)b;
    if (x->score != y->score) return y->score - x->score;
    return strcmp(x->item.label, y->item.label);
}

static int is_word_byte(unsigned char c) { return isalnum(c) || c == '_'; }

int code_complete_query(const char *prefix, int prefix_length, const code_symbols_t *document,
                        const char *text, size_t text_length, size_t word_start, int member,
                        code_candidate_t *out, int max) {
    scored_t list[SCORE_KEEP];
    int count = 0, keyword_count = 0, type_count = 0, result;
    const char *const *keywords = code_syntax_keywords(&keyword_count);
    const char *const *types = code_syntax_types(&type_count);
    if (prefix_length < 0 || max <= 0) return 0;
    if (!member) {
    offer_symbols(list, &count, SCORE_KEEP, document, 12, prefix, prefix_length);
    offer_symbols(list, &count, SCORE_KEEP, code_complete_headers(), 9, prefix, prefix_length);
    for (size_t i = 0; i < sizeof(g_builtins) / sizeof(g_builtins[0]); i++)
        offer(list, &count, SCORE_KEEP, g_builtins[i].name, g_builtins[i].signature, g_builtins[i].name, g_builtins[i].kind, 6, prefix, prefix_length);
    for (int i = 0; i < keyword_count; i++)
        offer(list, &count, SCORE_KEEP, keywords[i], "keyword", keywords[i], CODE_CANDIDATE_KEYWORD, 3, prefix, prefix_length);
    for (int i = 0; i < type_count; i++)
        offer(list, &count, SCORE_KEEP, types[i], "type", types[i], CODE_CANDIDATE_TYPE, 5, prefix, prefix_length);
    for (size_t i = 0; i < sizeof(g_snippets) / sizeof(g_snippets[0]); i++)
        offer(list, &count, SCORE_KEEP, g_snippets[i].trigger, g_snippets[i].detail, g_snippets[i].body, CODE_CANDIDATE_SNIPPET, 4, prefix, prefix_length);
    }
    for (size_t i = 0; i < text_length && count < SCORE_KEEP;) {
        size_t j;
        if (!is_word_byte((unsigned char)text[i]) || isdigit((unsigned char)text[i])) { i++; continue; }
        j = i;
        while (j < text_length && is_word_byte((unsigned char)text[j])) j++;
        if (i != word_start && j - i >= 3 && j - i < 60) {
            char word[64];
            memcpy(word, text + i, j - i);
            word[j - i] = '\0';
            offer(list, &count, SCORE_KEEP, word, NULL, word, CODE_CANDIDATE_WORD, 0, prefix, prefix_length);
        }
        i = j;
    }
    qsort(list, (size_t)count, sizeof(scored_t), compare_scored);
    result = count < max ? count : max;
    for (int i = 0; i < result; i++) out[i] = list[i].item;
    return result;
}

int code_complete_query_include(const char *prefix, int prefix_length, code_candidate_t *out, int max) {
    int result = 0;
    for (int i = 0; i < g_include_name_count && result < max; i++) {
        if (strncmp(g_include_names[i], prefix, (size_t)prefix_length) != 0) continue;
        memset(&out[result], 0, sizeof(out[result]));
        snprintf(out[result].label, sizeof(out[result].label), "%s", g_include_names[i]);
        snprintf(out[result].insert, sizeof(out[result].insert), "%s", g_include_names[i]);
        out[result].kind = CODE_CANDIDATE_FILE;
        result++;
    }
    return result;
}

int code_complete_signature(const code_symbols_t *document, const char *text, size_t cursor,
                            char *name_out, size_t name_capacity, char *signature_out, size_t signature_capacity,
                            int *parameter_index) {
    int depth = 0, commas = 0;
    size_t limit = cursor > 800 ? cursor - 800 : 0;
    size_t open = (size_t)-1, i = cursor;
    while (i > limit) {
        char c;
        i--;
        c = text[i];
        if (c == ';' || c == '{' || c == '}') return 0;
        if (c == ')' || c == ']') depth++;
        else if (c == '[') { if (depth > 0) depth--; }
        else if (c == '(') {
            if (depth == 0) { open = i; break; }
            depth--;
        } else if (c == ',' && depth == 0) commas++;
        else if (c == '"') {
            while (i > limit && text[i - 1] != '"') i--;
            if (i > limit) i--;
        }
    }
    if (open == (size_t)-1) return 0;
    {
        size_t end = open;
        size_t start;
        const code_symbol_t *symbol;
        const char *signature = NULL;
        while (end > 0 && (text[end - 1] == ' ' || text[end - 1] == '\t')) end--;
        start = end;
        while (start > 0 && is_word_byte((unsigned char)text[start - 1])) start--;
        if (start == end || end - start >= name_capacity || isdigit((unsigned char)text[start])) return 0;
        memcpy(name_out, text + start, end - start);
        name_out[end - start] = '\0';
        symbol = code_symbols_find(document, name_out, (int)(end - start));
        if (symbol != NULL) signature = code_symbol_signature(document, symbol);
        if (signature == NULL && g_headers_ready) {
            symbol = code_symbols_find(&g_headers, name_out, (int)(end - start));
            if (symbol != NULL) signature = code_symbol_signature(&g_headers, symbol);
        }
        if (signature == NULL)
            for (size_t k = 0; k < sizeof(g_builtins) / sizeof(g_builtins[0]); k++)
                if (strcmp(g_builtins[k].name, name_out) == 0 && g_builtins[k].kind == CODE_CANDIDATE_FUNCTION) { signature = g_builtins[k].signature; break; }
        if (signature == NULL) return 0;
        snprintf(signature_out, signature_capacity, "%s", signature);
        *parameter_index = commas;
    }
    return 1;
}
