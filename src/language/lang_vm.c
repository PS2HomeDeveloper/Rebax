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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "language/lang_ast.h"

#define LANG_MAX_ARGS 16
#define LANG_MAX_DEPTH 200

typedef struct {
    const char *name;
    lang_type_t type;
    lang_value_t value;
} lang_var_t;

typedef struct {
    const char *name;
    lang_builtin_fn fn;
    void *user;
} lang_builtin_t;

typedef enum { EX_OK, EX_BREAK, EX_CONTINUE, EX_RETURN, EX_ERROR } lang_exec_t;

struct lang_vm {
    const lang_program_t *program;
    lang_var_t *vars;
    int var_count, var_cap, global_count, frame_base, depth;
    lang_builtin_t *builtins;
    int builtin_count, builtin_cap;
    lang_output_fn output;
    void *output_user;
    lang_unknown_fn unknown;
    void *unknown_user;
    long long steps, step_limit;
    char error[256];
    lang_value_t ret;
};

int lang_vm_fail(lang_vm_t *vm, const char *message) {
    if (vm->error[0] == '\0') snprintf(vm->error, sizeof(vm->error), "%s", message != NULL ? message : "error");
    return -1;
}

static int fail_at(lang_vm_t *vm, const lang_node_t *node, const char *format, const char *detail) {
    char message[200];
    char full[256];
    snprintf(message, sizeof(message), format, detail != NULL ? detail : "");
    snprintf(full, sizeof(full), "line %d: %s", node != NULL ? node->line : 0, message);
    return lang_vm_fail(vm, full);
}

lang_vm_t *lang_vm_create(const lang_program_t *program) {
    lang_vm_t *vm = (lang_vm_t *)calloc(1, sizeof(lang_vm_t));
    if (vm == NULL) return NULL;
    vm->program = program;
    vm->step_limit = 20000000LL;
    return vm;
}

void lang_vm_destroy(lang_vm_t *vm) {
    if (vm == NULL) return;
    free(vm->vars);
    free(vm->builtins);
    free(vm);
}

int lang_vm_register(lang_vm_t *vm, const char *name, lang_builtin_fn fn, void *user) {
    if (vm == NULL || name == NULL || fn == NULL) return 0;
    for (int i = 0; i < vm->builtin_count; i++) {
        if (!strcmp(vm->builtins[i].name, name)) {
            vm->builtins[i].fn = fn;
            vm->builtins[i].user = user;
            return 1;
        }
    }
    if (vm->builtin_count == vm->builtin_cap) {
        int cap = vm->builtin_cap ? vm->builtin_cap * 2 : 64;
        lang_builtin_t *grown = (lang_builtin_t *)realloc(vm->builtins, sizeof(lang_builtin_t) * (size_t)cap);
        if (grown == NULL) return 0;
        vm->builtins = grown;
        vm->builtin_cap = cap;
    }
    vm->builtins[vm->builtin_count].name = name;
    vm->builtins[vm->builtin_count].fn = fn;
    vm->builtins[vm->builtin_count].user = user;
    vm->builtin_count++;
    return 1;
}

void lang_vm_set_output(lang_vm_t *vm, lang_output_fn output, void *user) { vm->output = output; vm->output_user = user; }
void lang_vm_set_unknown_handler(lang_vm_t *vm, lang_unknown_fn handler, void *user) { vm->unknown = handler; vm->unknown_user = user; }
void lang_vm_set_step_limit(lang_vm_t *vm, long long steps) { vm->step_limit = steps; }

void lang_vm_write(lang_vm_t *vm, const char *text) {
    if (vm->output != NULL) vm->output(text, vm->output_user);
    else fputs(text, stdout);
}

static lang_value_t make_int(long long i) { lang_value_t v; memset(&v, 0, sizeof(v)); v.type = LANG_INT; v.i = i; return v; }
static lang_value_t make_float(double f) { lang_value_t v; memset(&v, 0, sizeof(v)); v.type = LANG_FLOAT; v.f = f; return v; }
static lang_value_t make_void(void) { lang_value_t v; memset(&v, 0, sizeof(v)); v.type = LANG_VOID; return v; }

static double as_double(const lang_value_t *v) { return v->type == LANG_FLOAT ? v->f : (double)v->i; }

static int is_true(const lang_value_t *v) {
    if (v->type == LANG_FLOAT) return v->f != 0.0;
    if (v->type == LANG_STRING) return v->s != NULL;
    return v->i != 0;
}

static int coerce(lang_vm_t *vm, const lang_node_t *node, lang_type_t type, lang_value_t *v) {
    if (v->type == LANG_VOID) return fail_at(vm, node, "a function that returns nothing cannot be used as a value%s", "");
    if (v->type == LANG_STRING) return fail_at(vm, node, "text cannot be stored in a number variable%s", "");
    if (type == LANG_INT && v->type == LANG_FLOAT) *v = make_int((long long)v->f);
    else if (type == LANG_FLOAT && v->type == LANG_INT) *v = make_float((double)v->i);
    return 0;
}

static lang_var_t *find_var(lang_vm_t *vm, const char *name) {
    for (int i = vm->var_count - 1; i >= vm->frame_base; i--) if (!strcmp(vm->vars[i].name, name)) return &vm->vars[i];
    for (int i = vm->global_count - 1; i >= 0; i--) if (!strcmp(vm->vars[i].name, name)) return &vm->vars[i];
    return NULL;
}

static int push_var(lang_vm_t *vm, const char *name, lang_type_t type, lang_value_t value) {
    if (vm->var_count == vm->var_cap) {
        int cap = vm->var_cap ? vm->var_cap * 2 : 128;
        lang_var_t *grown = (lang_var_t *)realloc(vm->vars, sizeof(lang_var_t) * (size_t)cap);
        if (grown == NULL) return lang_vm_fail(vm, "out of memory");
        vm->vars = grown;
        vm->var_cap = cap;
    }
    vm->vars[vm->var_count].name = name;
    vm->vars[vm->var_count].type = type;
    vm->vars[vm->var_count].value = value;
    vm->var_count++;
    return 0;
}

static int tick(lang_vm_t *vm, const lang_node_t *node) {
    if (++vm->steps > vm->step_limit) return fail_at(vm, node, "the program ran for too long (maybe a loop that never ends)%s", "");
    return 0;
}

static int eval(lang_vm_t *vm, const lang_node_t *n, lang_value_t *out);
static lang_exec_t exec(lang_vm_t *vm, const lang_node_t *n);

static int arith(lang_vm_t *vm, const lang_node_t *n, const char *op, lang_value_t a, lang_value_t b, lang_value_t *out) {
    int both_int;
    if (a.type == LANG_VOID || b.type == LANG_VOID) return fail_at(vm, n, "a function that returns nothing cannot be used as a value%s", "");
    if (a.type == LANG_STRING || b.type == LANG_STRING) {
        if (a.type == LANG_STRING && b.type == LANG_STRING && (!strcmp(op, "==") || !strcmp(op, "!="))) {
            int same = a.s == b.s || (a.s != NULL && b.s != NULL && !strcmp(a.s, b.s));
            *out = make_int(!strcmp(op, "==") ? same : !same);
            return 0;
        }
        return fail_at(vm, n, "text cannot be used with '%s'", op);
    }
    both_int = a.type == LANG_INT && b.type == LANG_INT;
    if (!strcmp(op, "+") || !strcmp(op, "-") || !strcmp(op, "*")) {
        if (both_int) {
            unsigned long long x = (unsigned long long)a.i, y = (unsigned long long)b.i;
            *out = make_int((long long)(op[0] == '+' ? x + y : op[0] == '-' ? x - y : x * y));
        } else {
            double x = as_double(&a), y = as_double(&b);
            *out = make_float(op[0] == '+' ? x + y : op[0] == '-' ? x - y : x * y);
        }
        return 0;
    }
    if (!strcmp(op, "/") || !strcmp(op, "%")) {
        if (both_int) {
            if (b.i == 0) return fail_at(vm, n, "division by zero%s", "");
            if (b.i == -1) { *out = make_int(op[0] == '/' ? (long long)(0ULL - (unsigned long long)a.i) : 0); return 0; }
            *out = make_int(op[0] == '/' ? a.i / b.i : a.i % b.i);
            return 0;
        }
        if (op[0] == '%') return fail_at(vm, n, "'%%' needs whole numbers%s", "");
        if (as_double(&b) == 0.0) return fail_at(vm, n, "division by zero%s", "");
        *out = make_float(as_double(&a) / as_double(&b));
        return 0;
    }
    if (!strcmp(op, "==") || !strcmp(op, "!=") || !strcmp(op, "<") || !strcmp(op, ">") || !strcmp(op, "<=") || !strcmp(op, ">=")) {
        int r;
        if (both_int) {
            r = !strcmp(op, "==") ? a.i == b.i : !strcmp(op, "!=") ? a.i != b.i : !strcmp(op, "<") ? a.i < b.i :
                !strcmp(op, ">") ? a.i > b.i : !strcmp(op, "<=") ? a.i <= b.i : a.i >= b.i;
        } else {
            double x = as_double(&a), y = as_double(&b);
            r = !strcmp(op, "==") ? x == y : !strcmp(op, "!=") ? x != y : !strcmp(op, "<") ? x < y :
                !strcmp(op, ">") ? x > y : !strcmp(op, "<=") ? x <= y : x >= y;
        }
        *out = make_int(r);
        return 0;
    }
    if (!both_int) return fail_at(vm, n, "'%s' needs whole numbers", op);
    if (!strcmp(op, "&")) *out = make_int(a.i & b.i);
    else if (!strcmp(op, "|")) *out = make_int(a.i | b.i);
    else if (!strcmp(op, "^")) *out = make_int(a.i ^ b.i);
    else if (!strcmp(op, "<<")) *out = make_int((long long)((unsigned long long)a.i << (b.i & 63)));
    else if (!strcmp(op, ">>")) *out = make_int(a.i >> (b.i & 63));
    else return fail_at(vm, n, "unknown operator '%s'", op);
    return 0;
}

static int call_function(lang_vm_t *vm, const lang_node_t *n, lang_value_t *out) {
    lang_value_t args[LANG_MAX_ARGS];
    const lang_function_t *fn = NULL;
    int argc = n->count;
    if (argc > LANG_MAX_ARGS) return fail_at(vm, n, "too many arguments for '%s'", n->text);
    for (int i = 0; i < argc; i++) {
        if (eval(vm, n->list[i], &args[i]) != 0) return -1;
        if (args[i].type == LANG_VOID) return fail_at(vm, n, "a function that returns nothing cannot be used as a value%s", "");
    }
    for (int i = 0; i < vm->program->function_count; i++) {
        if (!strcmp(vm->program->functions[i].name, n->text) && vm->program->functions[i].body != NULL) { fn = &vm->program->functions[i]; break; }
    }
    if (fn != NULL) {
        int saved_base = vm->frame_base, saved_count = vm->var_count;
        lang_exec_t result;
        if (argc != fn->param_count) return fail_at(vm, n, "wrong number of arguments for '%s'", n->text);
        if (vm->depth >= LANG_MAX_DEPTH) return fail_at(vm, n, "too many nested calls in '%s'", n->text);
        vm->frame_base = vm->var_count;
        for (int i = 0; i < argc; i++) {
            if (coerce(vm, n, fn->params[i], &args[i]) != 0 || push_var(vm, fn->param_names[i], fn->params[i], args[i]) != 0) {
                vm->frame_base = saved_base;
                vm->var_count = saved_count;
                return -1;
            }
        }
        vm->depth++;
        vm->ret = make_void();
        result = exec(vm, fn->body);
        vm->depth--;
        vm->frame_base = saved_base;
        vm->var_count = saved_count;
        if (result == EX_ERROR) return -1;
        *out = result == EX_RETURN ? vm->ret : make_void();
        if (fn->type == LANG_VOID) *out = make_void();
        else if (out->type == LANG_VOID) *out = make_int(0);
        else if (coerce(vm, n, fn->type, out) != 0) return -1;
        return 0;
    }
    for (int i = 0; i < vm->builtin_count; i++) {
        if (!strcmp(vm->builtins[i].name, n->text)) {
            *out = make_void();
            if (vm->builtins[i].fn(vm, args, argc, out, vm->builtins[i].user) != 0) {
                if (vm->error[0] == '\0') fail_at(vm, n, "the function '%s' failed", n->text);
                return -1;
            }
            return 0;
        }
    }
    if (vm->unknown != NULL && vm->unknown(n->text, vm->unknown_user)) return fail_at(vm, n, "the function '%s' needs the build tools to run", n->text);
    return fail_at(vm, n, "the function '%s' is not available in the built-in simulator", n->text);
}

static int eval(lang_vm_t *vm, const lang_node_t *n, lang_value_t *out) {
    lang_value_t a, b;
    if (tick(vm, n) != 0) return -1;
    switch (n->kind) {
        case N_INT: *out = make_int(n->i); return 0;
        case N_FLOAT: *out = make_float(n->f); return 0;
        case N_STRING: out->type = LANG_STRING; out->s = n->text; out->i = 0; out->f = 0; return 0;
        case N_VAR: {
            lang_var_t *v = find_var(vm, n->text);
            if (v == NULL) return fail_at(vm, n, "'%s' is not defined", n->text);
            *out = v->value;
            return 0;
        }
        case N_CALL: return call_function(vm, n, out);
        case N_CAST:
            if (eval(vm, n->a, out) != 0) return -1;
            return coerce(vm, n, n->type, out);
        case N_UNARY:
            if (eval(vm, n->a, &a) != 0) return -1;
            if (a.type == LANG_STRING || a.type == LANG_VOID) return fail_at(vm, n, "'%c' needs a number", n->op);
            if (n->op[0] == '-') *out = a.type == LANG_FLOAT ? make_float(-a.f) : make_int((long long)(0ULL - (unsigned long long)a.i));
            else if (n->op[0] == '+') *out = a;
            else if (n->op[0] == '!') *out = make_int(!is_true(&a));
            else {
                if (a.type != LANG_INT) return fail_at(vm, n, "'~' needs a whole number%s", "");
                *out = make_int(~a.i);
            }
            return 0;
        case N_BINARY:
            if (n->op[0] == ',' && n->op[1] == '\0') {
                if (eval(vm, n->a, &a) != 0) return -1;
                return eval(vm, n->b, out);
            }
            if (!strcmp(n->op, "&&") || !strcmp(n->op, "||")) {
                int is_and = n->op[0] == '&';
                if (eval(vm, n->a, &a) != 0) return -1;
                if (is_true(&a) != is_and) { *out = make_int(!is_and); return 0; }
                if (eval(vm, n->b, &b) != 0) return -1;
                *out = make_int(is_true(&b));
                return 0;
            }
            if (eval(vm, n->a, &a) != 0 || eval(vm, n->b, &b) != 0) return -1;
            return arith(vm, n, n->op, a, b, out);
        case N_TERNARY:
            if (eval(vm, n->a, &a) != 0) return -1;
            return eval(vm, is_true(&a) ? n->b : n->c, out);
        case N_ASSIGN: {
            lang_var_t *v = find_var(vm, n->a->text);
            if (v == NULL) return fail_at(vm, n, "'%s' is not defined", n->a->text);
            if (eval(vm, n->b, &b) != 0) return -1;
            if (n->op[1] != '\0') {
                char op[4];
                size_t len = strlen(n->op);
                memcpy(op, n->op, len - 1);
                op[len - 1] = '\0';
                v = find_var(vm, n->a->text);
                if (arith(vm, n, op, v->value, b, &b) != 0) return -1;
            }
            if (coerce(vm, n, v->type, &b) != 0) return -1;
            v->value = b;
            *out = b;
            return 0;
        }
        case N_INCDEC: {
            lang_var_t *v = find_var(vm, n->a->text);
            lang_value_t one = make_int(1), updated;
            if (v == NULL) return fail_at(vm, n, "'%s' is not defined", n->a->text);
            a = v->value;
            if (arith(vm, n, n->op[0] == '+' ? "+" : "-", a, one, &updated) != 0) return -1;
            if (coerce(vm, n, v->type, &updated) != 0) return -1;
            v->value = updated;
            *out = n->prefix ? updated : a;
            return 0;
        }
        default:
            return fail_at(vm, n, "this expression is not supported%s", "");
    }
}

static lang_exec_t exec(lang_vm_t *vm, const lang_node_t *n) {
    lang_value_t v;
    lang_exec_t r;
    int mark;
    if (tick(vm, n) != 0) return EX_ERROR;
    switch (n->kind) {
        case S_EMPTY: return EX_OK;
        case S_EXPR: return eval(vm, n->a, &v) == 0 ? EX_OK : EX_ERROR;
        case S_DECL: {
            v = make_int(0);
            if (n->type == LANG_FLOAT) v = make_float(0.0);
            if (n->a != NULL) {
                if (eval(vm, n->a, &v) != 0 || coerce(vm, n, n->type, &v) != 0) return EX_ERROR;
            }
            return push_var(vm, n->text, n->type, v) == 0 ? EX_OK : EX_ERROR;
        }
        case S_BLOCK:
            mark = vm->var_count;
            for (int i = 0; i < n->count; i++) {
                r = exec(vm, n->list[i]);
                if (r != EX_OK) {
                    if (!n->prefix) vm->var_count = mark;
                    return r;
                }
            }
            if (!n->prefix) vm->var_count = mark;
            return EX_OK;
        case S_IF:
            if (eval(vm, n->a, &v) != 0) return EX_ERROR;
            if (is_true(&v)) return exec(vm, n->b);
            return n->c != NULL ? exec(vm, n->c) : EX_OK;
        case S_WHILE:
            for (;;) {
                if (eval(vm, n->a, &v) != 0) return EX_ERROR;
                if (!is_true(&v)) return EX_OK;
                r = exec(vm, n->b);
                if (r == EX_BREAK) return EX_OK;
                if (r == EX_RETURN || r == EX_ERROR) return r;
            }
        case S_FOR:
            mark = vm->var_count;
            if (n->a != NULL && (r = exec(vm, n->a)) != EX_OK) { vm->var_count = mark; return r; }
            for (;;) {
                if (n->b != NULL) {
                    if (eval(vm, n->b, &v) != 0) { vm->var_count = mark; return EX_ERROR; }
                    if (!is_true(&v)) break;
                }
                r = exec(vm, n->d);
                if (r == EX_BREAK) break;
                if (r == EX_RETURN || r == EX_ERROR) { vm->var_count = mark; return r; }
                if (n->c != NULL && eval(vm, n->c, &v) != 0) { vm->var_count = mark; return EX_ERROR; }
            }
            vm->var_count = mark;
            return EX_OK;
        case S_RETURN:
            vm->ret = make_void();
            if (n->a != NULL && eval(vm, n->a, &vm->ret) != 0) return EX_ERROR;
            return EX_RETURN;
        case S_BREAK: return EX_BREAK;
        case S_CONTINUE: return EX_CONTINUE;
        default:
            fail_at(vm, n, "this statement is not supported%s", "");
            return EX_ERROR;
    }
}

int lang_vm_run(lang_vm_t *vm, const char *entry, int *exit_code, char *error, size_t error_cap) {
    lang_node_t call;
    lang_value_t result;
    int ok = 0;
    vm->var_count = 0;
    vm->global_count = 0;
    vm->frame_base = 0;
    vm->depth = 0;
    vm->steps = 0;
    vm->error[0] = '\0';
    if (exit_code != NULL) *exit_code = 0;
    if (!lang_program_has_function(vm->program, entry)) {
        snprintf(vm->error, sizeof(vm->error), "the function '%s' was not found", entry);
    } else {
        ok = 1;
        for (int i = 0; i < vm->program->global_count && ok; i++) {
            if (exec(vm, vm->program->globals[i]) == EX_ERROR) ok = 0;
            vm->global_count = vm->var_count;
        }
        if (ok) {
            memset(&call, 0, sizeof(call));
            call.kind = N_CALL;
            call.text = (char *)entry;
            ok = call_function(vm, &call, &result) == 0;
            if (ok && exit_code != NULL && result.type == LANG_INT) *exit_code = (int)result.i;
        }
    }
    if (error != NULL && error_cap > 0) snprintf(error, error_cap, "%s", ok ? "" : vm->error);
    return ok;
}
