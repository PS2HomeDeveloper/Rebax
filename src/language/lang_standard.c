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
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "language/language.h"

#define OUT_CAP 4096

static double num(const lang_value_t *v) { return v->type == LANG_FLOAT ? v->f : (double)v->i; }
static int is_number(const lang_value_t *v) { return v->type == LANG_INT || v->type == LANG_FLOAT; }

static int need(lang_vm_t *vm, int argc, int count, const char *name) {
    char message[96];
    if (argc == count) return 0;
    snprintf(message, sizeof(message), "'%s' needs %d value(s)", name, count);
    return lang_vm_fail(vm, message);
}

static int need_numbers(lang_vm_t *vm, const lang_value_t *args, int argc, const char *name) {
    for (int i = 0; i < argc; i++) {
        if (!is_number(&args[i])) {
            char message[96];
            snprintf(message, sizeof(message), "'%s' needs numbers", name);
            return lang_vm_fail(vm, message);
        }
    }
    return 0;
}

static int std_printf(lang_vm_t *vm, const lang_value_t *args, int argc, lang_value_t *result, void *user) {
    char out[OUT_CAP];
    size_t n = 0;
    int next = 1;
    const char *f;
    (void)user;
    if (argc < 1 || args[0].type != LANG_STRING) return lang_vm_fail(vm, "'printf' needs a text first");
    f = args[0].s;
    while (*f && n + 1 < sizeof(out)) {
        char spec[32], piece[512];
        size_t len = 0;
        int written = 0;
        if (*f != '%') { out[n++] = *f++; continue; }
        f++;
        if (*f == '%') { out[n++] = '%'; f++; continue; }
        spec[len++] = '%';
        while (*f && strchr("-+ #0123456789.", *f) && len < sizeof(spec) - 6) spec[len++] = *f++;
        while (*f && strchr("lhzjt", *f)) f++;
        if (*f == '\0') return lang_vm_fail(vm, "the printf format is incomplete");
        if (next >= argc) return lang_vm_fail(vm, "printf has fewer values than the format asks for");
        switch (*f) {
            case 'd': case 'i':
                if (!is_number(&args[next])) return lang_vm_fail(vm, "printf: '%d' needs a number");
                spec[len++] = 'l'; spec[len++] = 'l'; spec[len++] = 'd'; spec[len] = '\0';
                written = snprintf(piece, sizeof(piece), spec, args[next].type == LANG_FLOAT ? (long long)args[next].f : args[next].i);
                break;
            case 'u': case 'x': case 'X': case 'o':
                if (!is_number(&args[next])) return lang_vm_fail(vm, "printf: the format needs a number");
                spec[len++] = 'l'; spec[len++] = 'l'; spec[len++] = *f; spec[len] = '\0';
                written = snprintf(piece, sizeof(piece), spec, (unsigned long long)(args[next].type == LANG_FLOAT ? (long long)args[next].f : args[next].i));
                break;
            case 'f': case 'F': case 'e': case 'E': case 'g': case 'G':
                if (!is_number(&args[next])) return lang_vm_fail(vm, "printf: the format needs a number");
                spec[len++] = *f; spec[len] = '\0';
                written = snprintf(piece, sizeof(piece), spec, num(&args[next]));
                break;
            case 'c':
                if (!is_number(&args[next])) return lang_vm_fail(vm, "printf: '%c' needs a number");
                spec[len++] = 'c'; spec[len] = '\0';
                written = snprintf(piece, sizeof(piece), spec, (int)(args[next].type == LANG_FLOAT ? (long long)args[next].f : args[next].i));
                break;
            case 's':
                if (args[next].type != LANG_STRING) return lang_vm_fail(vm, "printf: '%s' needs text");
                spec[len++] = 's'; spec[len] = '\0';
                written = snprintf(piece, sizeof(piece), spec, args[next].s != NULL ? args[next].s : "(null)");
                break;
            default:
                return lang_vm_fail(vm, "printf: this format is not supported");
        }
        f++;
        next++;
        if (written < 0) written = 0;
        if ((size_t)written >= sizeof(piece)) written = (int)sizeof(piece) - 1;
        if (n + (size_t)written >= sizeof(out)) written = (int)(sizeof(out) - 1 - n);
        memcpy(out + n, piece, (size_t)written);
        n += (size_t)written;
    }
    out[n] = '\0';
    lang_vm_write(vm, out);
    result->type = LANG_INT;
    result->i = (long long)n;
    return 0;
}

static int std_puts(lang_vm_t *vm, const lang_value_t *args, int argc, lang_value_t *result, void *user) {
    (void)user;
    if (need(vm, argc, 1, "puts") != 0) return -1;
    if (args[0].type != LANG_STRING) return lang_vm_fail(vm, "'puts' needs text");
    lang_vm_write(vm, args[0].s);
    lang_vm_write(vm, "\n");
    result->type = LANG_INT;
    result->i = 1;
    return 0;
}

static int std_putchar(lang_vm_t *vm, const lang_value_t *args, int argc, lang_value_t *result, void *user) {
    char text[2];
    (void)user;
    if (need(vm, argc, 1, "putchar") != 0 || need_numbers(vm, args, argc, "putchar") != 0) return -1;
    text[0] = (char)(args[0].type == LANG_FLOAT ? (long long)args[0].f : args[0].i);
    text[1] = '\0';
    lang_vm_write(vm, text);
    result->type = LANG_INT;
    result->i = (unsigned char)text[0];
    return 0;
}

static int std_abs(lang_vm_t *vm, const lang_value_t *args, int argc, lang_value_t *result, void *user) {
    (void)user;
    if (need(vm, argc, 1, "abs") != 0 || need_numbers(vm, args, argc, "abs") != 0) return -1;
    result->type = LANG_INT;
    result->i = args[0].type == LANG_FLOAT ? (long long)fabs(args[0].f) : (args[0].i < 0 ? -args[0].i : args[0].i);
    return 0;
}

#define MATH1(NAME, EXPR) \
    static int std_##NAME(lang_vm_t *vm, const lang_value_t *args, int argc, lang_value_t *result, void *user) { \
        double x; \
        (void)user; \
        if (need(vm, argc, 1, #NAME) != 0 || need_numbers(vm, args, argc, #NAME) != 0) return -1; \
        x = num(&args[0]); \
        result->type = LANG_FLOAT; \
        result->f = (EXPR); \
        return 0; \
    }
#define MATH2(NAME, EXPR) \
    static int std_##NAME(lang_vm_t *vm, const lang_value_t *args, int argc, lang_value_t *result, void *user) { \
        double x, y; \
        (void)user; \
        if (need(vm, argc, 2, #NAME) != 0 || need_numbers(vm, args, argc, #NAME) != 0) return -1; \
        x = num(&args[0]); \
        y = num(&args[1]); \
        result->type = LANG_FLOAT; \
        result->f = (EXPR); \
        return 0; \
    }

MATH1(sqrt, sqrt(x))
MATH1(sin, sin(x))
MATH1(cos, cos(x))
MATH1(tan, tan(x))
MATH1(atan, atan(x))
MATH1(floor, floor(x))
MATH1(ceil, ceil(x))
MATH1(round, round(x))
MATH1(fabs, fabs(x))
MATH1(exp, exp(x))
MATH1(log, log(x))
MATH1(log10, log10(x))
MATH2(pow, pow(x, y))
MATH2(atan2, atan2(x, y))
MATH2(fmod, fmod(x, y))

static int std_strlen(lang_vm_t *vm, const lang_value_t *args, int argc, lang_value_t *result, void *user) {
    (void)user;
    if (need(vm, argc, 1, "strlen") != 0) return -1;
    if (args[0].type != LANG_STRING) return lang_vm_fail(vm, "'strlen' needs text");
    result->type = LANG_INT;
    result->i = (long long)strlen(args[0].s);
    return 0;
}

static int std_strcmp(lang_vm_t *vm, const lang_value_t *args, int argc, lang_value_t *result, void *user) {
    (void)user;
    if (need(vm, argc, 2, "strcmp") != 0) return -1;
    if (args[0].type != LANG_STRING || args[1].type != LANG_STRING) return lang_vm_fail(vm, "'strcmp' needs two texts");
    result->type = LANG_INT;
    result->i = strcmp(args[0].s, args[1].s);
    return 0;
}

static int std_atoi(lang_vm_t *vm, const lang_value_t *args, int argc, lang_value_t *result, void *user) {
    (void)user;
    if (need(vm, argc, 1, "atoi") != 0) return -1;
    if (args[0].type != LANG_STRING) return lang_vm_fail(vm, "'atoi' needs text");
    result->type = LANG_INT;
    result->i = atoi(args[0].s);
    return 0;
}

static int std_atof(lang_vm_t *vm, const lang_value_t *args, int argc, lang_value_t *result, void *user) {
    (void)user;
    if (need(vm, argc, 1, "atof") != 0) return -1;
    if (args[0].type != LANG_STRING) return lang_vm_fail(vm, "'atof' needs text");
    result->type = LANG_FLOAT;
    result->f = atof(args[0].s);
    return 0;
}

static unsigned int g_seed = 1;

static int std_srand(lang_vm_t *vm, const lang_value_t *args, int argc, lang_value_t *result, void *user) {
    (void)user;
    (void)result;
    if (need(vm, argc, 1, "srand") != 0 || need_numbers(vm, args, argc, "srand") != 0) return -1;
    g_seed = (unsigned int)(args[0].type == LANG_FLOAT ? (long long)args[0].f : args[0].i);
    return 0;
}

static int std_rand(lang_vm_t *vm, const lang_value_t *args, int argc, lang_value_t *result, void *user) {
    (void)args;
    (void)user;
    if (need(vm, argc, 0, "rand") != 0) return -1;
    g_seed = g_seed * 1103515245u + 12345u;
    result->type = LANG_INT;
    result->i = (long long)((g_seed >> 16) & 0x7fff);
    return 0;
}

#define CTYPE1(NAME, EXPR) \
    static int std_##NAME(lang_vm_t *vm, const lang_value_t *args, int argc, lang_value_t *result, void *user) { \
        int c; \
        (void)user; \
        if (need(vm, argc, 1, #NAME) != 0 || need_numbers(vm, args, argc, #NAME) != 0) return -1; \
        c = (int)(args[0].type == LANG_FLOAT ? (long long)args[0].f : args[0].i); \
        result->type = LANG_INT; \
        result->i = (EXPR); \
        return 0; \
    }

CTYPE1(toupper, (c >= 0 && c < 256) ? toupper(c) : c)
CTYPE1(tolower, (c >= 0 && c < 256) ? tolower(c) : c)
CTYPE1(isdigit, (c >= 0 && c < 256) ? isdigit(c) != 0 : 0)
CTYPE1(isalpha, (c >= 0 && c < 256) ? isalpha(c) != 0 : 0)
CTYPE1(isspace, (c >= 0 && c < 256) ? isspace(c) != 0 : 0)

void lang_vm_register_standard(lang_vm_t *vm) {
    lang_vm_register(vm, "printf", std_printf, NULL);
    lang_vm_register(vm, "puts", std_puts, NULL);
    lang_vm_register(vm, "putchar", std_putchar, NULL);
    lang_vm_register(vm, "abs", std_abs, NULL);
    lang_vm_register(vm, "labs", std_abs, NULL);
    lang_vm_register(vm, "sqrt", std_sqrt, NULL);
    lang_vm_register(vm, "sin", std_sin, NULL);
    lang_vm_register(vm, "cos", std_cos, NULL);
    lang_vm_register(vm, "tan", std_tan, NULL);
    lang_vm_register(vm, "atan", std_atan, NULL);
    lang_vm_register(vm, "atan2", std_atan2, NULL);
    lang_vm_register(vm, "floor", std_floor, NULL);
    lang_vm_register(vm, "ceil", std_ceil, NULL);
    lang_vm_register(vm, "round", std_round, NULL);
    lang_vm_register(vm, "fabs", std_fabs, NULL);
    lang_vm_register(vm, "fmod", std_fmod, NULL);
    lang_vm_register(vm, "pow", std_pow, NULL);
    lang_vm_register(vm, "exp", std_exp, NULL);
    lang_vm_register(vm, "log", std_log, NULL);
    lang_vm_register(vm, "log10", std_log10, NULL);
    lang_vm_register(vm, "strlen", std_strlen, NULL);
    lang_vm_register(vm, "strcmp", std_strcmp, NULL);
    lang_vm_register(vm, "atoi", std_atoi, NULL);
    lang_vm_register(vm, "atof", std_atof, NULL);
    lang_vm_register(vm, "rand", std_rand, NULL);
    lang_vm_register(vm, "srand", std_srand, NULL);
    lang_vm_register(vm, "toupper", std_toupper, NULL);
    lang_vm_register(vm, "tolower", std_tolower, NULL);
    lang_vm_register(vm, "isdigit", std_isdigit, NULL);
    lang_vm_register(vm, "isalpha", std_isalpha, NULL);
    lang_vm_register(vm, "isspace", std_isspace, NULL);
}
