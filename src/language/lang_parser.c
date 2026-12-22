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
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "language/lang_ast.h"

typedef struct {
    lang_program_t *program;
    const char *src;
    int pos;
    int line;
    lang_token_t tok;
    jmp_buf fail;
    char *error;
    size_t error_cap;
} parser_t;

static void fail(parser_t *p, const char *format, const char *detail) {
    if (p->error != NULL && p->error_cap > 0) {
        char message[200];
        snprintf(message, sizeof(message), format, detail != NULL ? detail : "");
        snprintf(p->error, p->error_cap, "line %d: %s", p->tok.line > 0 ? p->tok.line : p->line, message);
    }
    longjmp(p->fail, 1);
}

static char *pool_copy(parser_t *p, const char *text, size_t length) {
    lang_program_t *program = p->program;
    char *copy = (char *)malloc(length + 1);
    if (copy == NULL) fail(p, "out of memory%s", "");
    memcpy(copy, text, length);
    copy[length] = '\0';
    if (program->string_count == program->string_cap) {
        int cap = program->string_cap ? program->string_cap * 2 : 32;
        char **grown = (char **)realloc(program->strings, sizeof(char *) * (size_t)cap);
        if (grown == NULL) {
            free(copy);
            fail(p, "out of memory%s", "");
        }
        program->strings = grown;
        program->string_cap = cap;
    }
    program->strings[program->string_count++] = copy;
    return copy;
}

static lang_node_t *node_new(parser_t *p, lang_node_kind_t kind) {
    lang_node_t *node = (lang_node_t *)calloc(1, sizeof(lang_node_t));
    if (node == NULL) fail(p, "out of memory%s", "");
    node->kind = kind;
    node->line = p->tok.line;
    node->next_alloc = p->program->allocations;
    p->program->allocations = node;
    return node;
}

static void node_push(parser_t *p, lang_node_t *parent, lang_node_t *child) {
    lang_node_t **grown = (lang_node_t **)realloc(parent->list, sizeof(lang_node_t *) * (size_t)(parent->count + 1));
    if (grown == NULL) fail(p, "out of memory%s", "");
    parent->list = grown;
    parent->list[parent->count++] = child;
}

static int escape_char(parser_t *p, char c) {
    switch (c) {
        case 'n': return '\n';
        case 't': return '\t';
        case 'r': return '\r';
        case '0': return '\0';
        case '\\': return '\\';
        case '\'': return '\'';
        case '"': return '"';
        default: fail(p, "unknown escape sequence%s", ""); return 0;
    }
}

static void next_token(parser_t *p) {
    lang_token_t *t = &p->tok;
    const char *s = p->src;
    t->text[0] = '\0';
    t->str = NULL;
    for (;;) {
        char c = s[p->pos];
        if (c == '\n') { p->line++; p->pos++; }
        else if (c == ' ' || c == '\t' || c == '\r') p->pos++;
        else if (c == '/' && s[p->pos + 1] == '/') { while (s[p->pos] && s[p->pos] != '\n') p->pos++; }
        else if (c == '/' && s[p->pos + 1] == '*') {
            p->pos += 2;
            while (s[p->pos] && !(s[p->pos] == '*' && s[p->pos + 1] == '/')) { if (s[p->pos] == '\n') p->line++; p->pos++; }
            if (s[p->pos]) p->pos += 2;
        } else if (c == '#') {
            while (s[p->pos] && s[p->pos] != '\n') {
                if (s[p->pos] == '\\' && s[p->pos + 1] == '\n') { p->line++; p->pos++; }
                p->pos++;
            }
        } else break;
    }
    t->line = p->line;
    if (s[p->pos] == '\0') { t->kind = T_EOF; return; }
    if (isalpha((unsigned char)s[p->pos]) || s[p->pos] == '_') {
        int n = 0;
        while (isalnum((unsigned char)s[p->pos]) || s[p->pos] == '_') {
            if (n < (int)sizeof(t->text) - 1) t->text[n++] = s[p->pos];
            p->pos++;
        }
        t->text[n] = '\0';
        t->kind = T_IDENT;
        return;
    }
    if (isdigit((unsigned char)s[p->pos]) || (s[p->pos] == '.' && isdigit((unsigned char)s[p->pos + 1]))) {
        char *end;
        int start = p->pos;
        int is_float = 0;
        if (s[p->pos] == '0' && (s[p->pos + 1] == 'x' || s[p->pos + 1] == 'X')) {
            t->i = (long long)strtoull(s + p->pos, &end, 16);
            p->pos = (int)(end - s);
        } else {
            while (isdigit((unsigned char)s[p->pos])) p->pos++;
            if (s[p->pos] == '.') { is_float = 1; p->pos++; while (isdigit((unsigned char)s[p->pos])) p->pos++; }
            if (s[p->pos] == 'e' || s[p->pos] == 'E') {
                int save = p->pos;
                p->pos++;
                if (s[p->pos] == '+' || s[p->pos] == '-') p->pos++;
                if (isdigit((unsigned char)s[p->pos])) { is_float = 1; while (isdigit((unsigned char)s[p->pos])) p->pos++; }
                else p->pos = save;
            }
            if (is_float) t->f = strtod(s + start, NULL);
            else t->i = strtoll(s + start, NULL, 10);
        }
        while (s[p->pos] == 'f' || s[p->pos] == 'F' || s[p->pos] == 'l' || s[p->pos] == 'L' || s[p->pos] == 'u' || s[p->pos] == 'U') {
            if (s[p->pos] == 'f' || s[p->pos] == 'F') { if (!is_float) { t->f = (double)t->i; } is_float = 1; }
            p->pos++;
        }
        t->kind = is_float ? T_FLOAT : T_INT;
        return;
    }
    if (s[p->pos] == '"') {
        char *buffer;
        size_t n = 0, cap = 64;
        p->pos++;
        buffer = (char *)malloc(cap);
        if (buffer == NULL) fail(p, "out of memory%s", "");
        while (s[p->pos] != '"') {
            char c = s[p->pos];
            if (c == '\0' || c == '\n') { free(buffer); fail(p, "the text is not closed%s", ""); }
            if (c == '\\') { p->pos++; c = (char)escape_char(p, s[p->pos]); }
            if (n + 2 > cap) {
                char *grown;
                cap *= 2;
                grown = (char *)realloc(buffer, cap);
                if (grown == NULL) { free(buffer); fail(p, "out of memory%s", ""); }
                buffer = grown;
            }
            buffer[n++] = c;
            p->pos++;
        }
        p->pos++;
        t->str = pool_copy(p, buffer, n);
        free(buffer);
        t->kind = T_STRING;
        return;
    }
    if (s[p->pos] == '\'') {
        char c;
        p->pos++;
        c = s[p->pos];
        if (c == '\\') { p->pos++; c = (char)escape_char(p, s[p->pos]); }
        p->pos++;
        if (s[p->pos] != '\'') fail(p, "the character is not closed%s", "");
        p->pos++;
        t->i = (unsigned char)c;
        t->kind = T_INT;
        return;
    }
    {
        static const char *three[] = { "<<=", ">>=", NULL };
        static const char *two[] = { "==", "!=", "<=", ">=", "&&", "||", "++", "--", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<", ">>", "->", NULL };
        for (int i = 0; three[i]; i++) if (strncmp(s + p->pos, three[i], 3) == 0) { memcpy(t->text, three[i], 4); t->kind = T_PUNCT; p->pos += 3; return; }
        for (int i = 0; two[i]; i++) if (strncmp(s + p->pos, two[i], 2) == 0) { memcpy(t->text, two[i], 3); t->kind = T_PUNCT; p->pos += 2; return; }
        t->text[0] = s[p->pos++];
        t->text[1] = '\0';
        t->kind = T_PUNCT;
    }
}

static int is_punct(parser_t *p, const char *text) { return p->tok.kind == T_PUNCT && strcmp(p->tok.text, text) == 0; }
static int is_word(parser_t *p, const char *text) { return p->tok.kind == T_IDENT && strcmp(p->tok.text, text) == 0; }
static int accept(parser_t *p, const char *text) { if (is_punct(p, text)) { next_token(p); return 1; } return 0; }
static void expect(parser_t *p, const char *text) {
    if (!accept(p, text)) fail(p, "expected '%s'", text);
}

static int is_qualifier(const char *w) {
    return !strcmp(w, "const") || !strcmp(w, "static") || !strcmp(w, "unsigned") || !strcmp(w, "signed") ||
           !strcmp(w, "register") || !strcmp(w, "volatile") || !strcmp(w, "extern") || !strcmp(w, "inline");
}

static int is_type_word(parser_t *p, const char *w) {
    if (!strcmp(w, "int") || !strcmp(w, "long") || !strcmp(w, "short") || !strcmp(w, "char") || !strcmp(w, "float") ||
        !strcmp(w, "double") || !strcmp(w, "void")) return 1;
    return p->program->dialect == LANG_DIALECT_CPP && !strcmp(w, "bool");
}

static int starts_type(parser_t *p) {
    return p->tok.kind == T_IDENT && (is_qualifier(p->tok.text) || is_type_word(p, p->tok.text));
}

static lang_type_t parse_type(parser_t *p) {
    lang_type_t type = LANG_INT;
    int seen = 0;
    while (p->tok.kind == T_IDENT && (is_qualifier(p->tok.text) || is_type_word(p, p->tok.text))) {
        const char *w = p->tok.text;
        if (!is_qualifier(w)) {
            if (!strcmp(w, "float") || !strcmp(w, "double")) type = LANG_FLOAT;
            else if (!strcmp(w, "void")) type = LANG_VOID;
            else if (!(seen && type == LANG_FLOAT)) type = LANG_INT;
            seen = 1;
        }
        next_token(p);
    }
    if (is_punct(p, "*")) fail(p, "pointers are not supported yet%s", "");
    return type;
}

static lang_node_t *parse_expr(parser_t *p);
static lang_node_t *parse_assign(parser_t *p);

static lang_node_t *parse_primary(parser_t *p) {
    lang_node_t *n;
    if (p->tok.kind == T_INT) { n = node_new(p, N_INT); n->i = p->tok.i; next_token(p); return n; }
    if (p->tok.kind == T_FLOAT) { n = node_new(p, N_FLOAT); n->f = p->tok.f; next_token(p); return n; }
    if (p->tok.kind == T_STRING) {
        n = node_new(p, N_STRING);
        n->text = p->tok.str;
        next_token(p);
        while (p->tok.kind == T_STRING) {
            size_t a = strlen(n->text), b = strlen(p->tok.str);
            char *joined = (char *)malloc(a + b + 1);
            if (joined == NULL) fail(p, "out of memory%s", "");
            memcpy(joined, n->text, a);
            memcpy(joined + a, p->tok.str, b + 1);
            n->text = pool_copy(p, joined, a + b);
            free(joined);
            next_token(p);
        }
        return n;
    }
    if (p->tok.kind == T_IDENT) {
        char name[64];
        snprintf(name, sizeof(name), "%s", p->tok.text);
        if (p->program->dialect == LANG_DIALECT_CPP && (!strcmp(name, "true") || !strcmp(name, "false"))) {
            n = node_new(p, N_INT);
            n->i = name[0] == 't';
            next_token(p);
            return n;
        }
        if (is_type_word(p, name) || is_qualifier(name)) fail(p, "a type name is not allowed here: %s", name);
        n = node_new(p, N_VAR);
        n->text = pool_copy(p, name, strlen(name));
        next_token(p);
        if (is_punct(p, "(")) {
            n->kind = N_CALL;
            next_token(p);
            if (!is_punct(p, ")")) {
                do node_push(p, n, parse_assign(p)); while (accept(p, ","));
            }
            expect(p, ")");
        }
        return n;
    }
    if (accept(p, "(")) {
        n = parse_expr(p);
        expect(p, ")");
        return n;
    }
    fail(p, "unexpected '%s'", p->tok.kind == T_EOF ? "end of file" : p->tok.text);
    return NULL;
}

static lang_node_t *parse_postfix(parser_t *p) {
    lang_node_t *n = parse_primary(p);
    if (is_punct(p, "++") || is_punct(p, "--")) {
        lang_node_t *w;
        if (n->kind != N_VAR) fail(p, "only a variable can use %s", p->tok.text);
        w = node_new(p, N_INCDEC);
        memcpy(w->op, p->tok.text, 3);
        w->prefix = 0;
        w->a = n;
        next_token(p);
        return w;
    }
    return n;
}

static lang_node_t *parse_unary(parser_t *p) {
    if (p->tok.kind == T_PUNCT && (is_punct(p, "-") || is_punct(p, "+") || is_punct(p, "!") || is_punct(p, "~"))) {
        lang_node_t *n = node_new(p, N_UNARY);
        n->op[0] = p->tok.text[0];
        next_token(p);
        n->a = parse_unary(p);
        return n;
    }
    if (is_punct(p, "++") || is_punct(p, "--")) {
        lang_node_t *n = node_new(p, N_INCDEC);
        memcpy(n->op, p->tok.text, 3);
        n->prefix = 1;
        next_token(p);
        n->a = parse_unary(p);
        if (n->a->kind != N_VAR) fail(p, "only a variable can use %s", n->op);
        return n;
    }
    if (is_punct(p, "(")) {
        int save_pos = p->pos, save_line = p->line;
        lang_token_t save_tok = p->tok;
        next_token(p);
        if (starts_type(p)) {
            lang_node_t *n = node_new(p, N_CAST);
            n->type = parse_type(p);
            expect(p, ")");
            n->a = parse_unary(p);
            return n;
        }
        p->pos = save_pos;
        p->line = save_line;
        p->tok = save_tok;
    }
    return parse_postfix(p);
}

static int precedence(const char *op) {
    static const struct { const char *op; int level; } table[] = {
        { "||", 1 }, { "&&", 2 }, { "|", 3 }, { "^", 4 }, { "&", 5 }, { "==", 6 }, { "!=", 6 },
        { "<", 7 }, { ">", 7 }, { "<=", 7 }, { ">=", 7 }, { "<<", 8 }, { ">>", 8 },
        { "+", 9 }, { "-", 9 }, { "*", 10 }, { "/", 10 }, { "%", 10 }
    };
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) if (!strcmp(table[i].op, op)) return table[i].level;
    return 0;
}

static lang_node_t *parse_binary(parser_t *p, int min_level) {
    lang_node_t *left = parse_unary(p);
    for (;;) {
        int level = p->tok.kind == T_PUNCT ? precedence(p->tok.text) : 0;
        lang_node_t *n;
        if (level == 0 || level < min_level) return left;
        n = node_new(p, N_BINARY);
        memcpy(n->op, p->tok.text, 3);
        next_token(p);
        n->a = left;
        n->b = parse_binary(p, level + 1);
        left = n;
    }
}

static int is_assign_op(const char *t) {
    static const char *ops[] = { "=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=", NULL };
    for (int i = 0; ops[i]; i++) if (!strcmp(ops[i], t)) return 1;
    return 0;
}

static lang_node_t *parse_assign(parser_t *p) {
    lang_node_t *left = parse_binary(p, 1);
    if (is_punct(p, "?")) {
        lang_node_t *n = node_new(p, N_TERNARY);
        next_token(p);
        n->a = left;
        n->b = parse_assign(p);
        expect(p, ":");
        n->c = parse_assign(p);
        return n;
    }
    if (p->tok.kind == T_PUNCT && is_assign_op(p->tok.text)) {
        lang_node_t *n;
        if (left->kind != N_VAR) fail(p, "the left side of '%s' must be a variable", p->tok.text);
        n = node_new(p, N_ASSIGN);
        memcpy(n->op, p->tok.text, 4 > sizeof(n->op) ? sizeof(n->op) : 4);
        n->op[3] = '\0';
        next_token(p);
        n->a = left;
        n->b = parse_assign(p);
        return n;
    }
    return left;
}

static lang_node_t *parse_expr(parser_t *p) {
    lang_node_t *n = parse_assign(p);
    while (is_punct(p, ",")) {
        lang_node_t *seq = node_new(p, N_BINARY);
        next_token(p);
        seq->op[0] = ',';
        seq->a = n;
        seq->b = parse_assign(p);
        n = seq;
    }
    return n;
}

static lang_node_t *parse_statement(parser_t *p);

static lang_node_t *parse_declaration(parser_t *p) {
    lang_node_t *block = node_new(p, S_BLOCK);
    lang_type_t type = parse_type(p);
    block->prefix = 1;
    if (type == LANG_VOID) fail(p, "a variable cannot be void%s", "");
    do {
        lang_node_t *d = node_new(p, S_DECL);
        if (p->tok.kind != T_IDENT) fail(p, "expected a variable name%s", "");
        d->type = type;
        d->text = pool_copy(p, p->tok.text, strlen(p->tok.text));
        next_token(p);
        if (is_punct(p, "[")) fail(p, "arrays are not supported yet%s", "");
        if (accept(p, "=")) d->a = parse_assign(p);
        node_push(p, block, d);
    } while (accept(p, ","));
    expect(p, ";");
    return block;
}

static lang_node_t *parse_block(parser_t *p) {
    lang_node_t *block = node_new(p, S_BLOCK);
    expect(p, "{");
    while (!is_punct(p, "}")) {
        if (p->tok.kind == T_EOF) fail(p, "the block is not closed, expected '}'%s", "");
        node_push(p, block, parse_statement(p));
    }
    next_token(p);
    return block;
}

static lang_node_t *parse_statement(parser_t *p) {
    lang_node_t *n;
    if (is_punct(p, "{")) return parse_block(p);
    if (accept(p, ";")) return node_new(p, S_EMPTY);
    if (starts_type(p)) return parse_declaration(p);
    if (is_word(p, "if")) {
        n = node_new(p, S_IF);
        next_token(p);
        expect(p, "(");
        n->a = parse_expr(p);
        expect(p, ")");
        n->b = parse_statement(p);
        if (is_word(p, "else")) { next_token(p); n->c = parse_statement(p); }
        return n;
    }
    if (is_word(p, "while")) {
        n = node_new(p, S_WHILE);
        next_token(p);
        expect(p, "(");
        n->a = parse_expr(p);
        expect(p, ")");
        n->b = parse_statement(p);
        return n;
    }
    if (is_word(p, "for")) {
        n = node_new(p, S_FOR);
        next_token(p);
        expect(p, "(");
        if (is_punct(p, ";")) next_token(p);
        else if (starts_type(p)) n->a = parse_declaration(p);
        else { n->a = node_new(p, S_EXPR); n->a->a = parse_expr(p); expect(p, ";"); }
        if (!is_punct(p, ";")) n->b = parse_expr(p);
        expect(p, ";");
        if (!is_punct(p, ")")) n->c = parse_expr(p);
        expect(p, ")");
        n->d = parse_statement(p);
        return n;
    }
    if (is_word(p, "return")) {
        n = node_new(p, S_RETURN);
        next_token(p);
        if (!is_punct(p, ";")) n->a = parse_expr(p);
        expect(p, ";");
        return n;
    }
    if (is_word(p, "break")) { n = node_new(p, S_BREAK); next_token(p); expect(p, ";"); return n; }
    if (is_word(p, "continue")) { n = node_new(p, S_CONTINUE); next_token(p); expect(p, ";"); return n; }
    n = node_new(p, S_EXPR);
    n->a = parse_expr(p);
    expect(p, ";");
    return n;
}

static void parse_top_level(parser_t *p) {
    lang_program_t *program = p->program;
    lang_type_t type = parse_type(p);
    char name[64];
    if (p->tok.kind != T_IDENT) fail(p, "expected a name%s", "");
    snprintf(name, sizeof(name), "%s", p->tok.text);
    next_token(p);
    if (is_punct(p, "(")) {
        lang_function_t *f;
        if (program->function_count == program->function_cap) {
            int cap = program->function_cap ? program->function_cap * 2 : 16;
            lang_function_t *grown = (lang_function_t *)realloc(program->functions, sizeof(lang_function_t) * (size_t)cap);
            if (grown == NULL) fail(p, "out of memory%s", "");
            program->functions = grown;
            program->function_cap = cap;
        }
        f = &program->functions[program->function_count];
        memset(f, 0, sizeof(*f));
        f->name = pool_copy(p, name, strlen(name));
        f->type = type;
        next_token(p);
        if (is_word(p, "void")) {
            int save_pos = p->pos, save_line = p->line;
            lang_token_t save_tok = p->tok;
            next_token(p);
            if (!is_punct(p, ")")) { p->pos = save_pos; p->line = save_line; p->tok = save_tok; }
        }
        if (!is_punct(p, ")")) {
            do {
                lang_type_t pt;
                if (f->param_count >= 8) fail(p, "a function can have at most 8 parameters%s", "");
                pt = parse_type(p);
                if (p->tok.kind != T_IDENT) fail(p, "expected a parameter name%s", "");
                f->params[f->param_count] = pt;
                f->param_names[f->param_count] = pool_copy(p, p->tok.text, strlen(p->tok.text));
                f->param_count++;
                next_token(p);
            } while (accept(p, ","));
        }
        expect(p, ")");
        for (int i = 0; i < program->function_count; i++) {
            if (!strcmp(program->functions[i].name, name)) fail(p, "the function '%s' is defined twice", name);
        }
        program->function_count++;
        if (accept(p, ";")) { program->function_count--; return; }
        f->body = parse_block(p);
        return;
    }
    {
        lang_node_t *block = node_new(p, S_BLOCK);
        block->prefix = 1;
        for (;;) {
            lang_node_t *d = node_new(p, S_DECL);
            d->type = type;
            d->text = pool_copy(p, name, strlen(name));
            if (accept(p, "=")) d->a = parse_assign(p);
            node_push(p, block, d);
            if (!accept(p, ",")) break;
            if (p->tok.kind != T_IDENT) fail(p, "expected a variable name%s", "");
            snprintf(name, sizeof(name), "%s", p->tok.text);
            next_token(p);
        }
        expect(p, ";");
        if (program->global_count == program->global_cap) {
            int cap = program->global_cap ? program->global_cap * 2 : 16;
            lang_node_t **grown = (lang_node_t **)realloc(program->globals, sizeof(lang_node_t *) * (size_t)cap);
            if (grown == NULL) fail(p, "out of memory%s", "");
            program->globals = grown;
            program->global_cap = cap;
        }
        program->globals[program->global_count++] = block;
    }
}

lang_program_t *lang_parse(const char *source, lang_dialect_t dialect, char *error, size_t error_cap) {
    parser_t p;
    lang_program_t *program = (lang_program_t *)calloc(1, sizeof(lang_program_t));
    if (program == NULL) return NULL;
    memset(&p, 0, sizeof(p));
    program->dialect = dialect;
    p.program = program;
    p.src = source != NULL ? source : "";
    p.line = 1;
    p.error = error;
    p.error_cap = error_cap;
    if (error != NULL && error_cap > 0) error[0] = '\0';
    if (setjmp(p.fail) != 0) {
        lang_program_free(program);
        return NULL;
    }
    next_token(&p);
    while (p.tok.kind != T_EOF) parse_top_level(&p);
    return program;
}

void lang_program_free(lang_program_t *program) {
    lang_node_t *n;
    if (program == NULL) return;
    n = program->allocations;
    while (n != NULL) {
        lang_node_t *next = n->next_alloc;
        free(n->list);
        free(n);
        n = next;
    }
    for (int i = 0; i < program->string_count; i++) free(program->strings[i]);
    free(program->strings);
    free(program->functions);
    free(program->globals);
    free(program);
}

int lang_program_has_function(const lang_program_t *program, const char *name) {
    if (program == NULL || name == NULL) return 0;
    for (int i = 0; i < program->function_count; i++) if (!strcmp(program->functions[i].name, name)) return 1;
    return 0;
}
