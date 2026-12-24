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

#include "app/i18n.h"
#include "editor/development/script/code_buffer.h"
#include "editor/development/script/code_complete.h"
#include "editor/development/script/code_syntax.h"
#include "editor/core/diagnostics.h"
#include "editor/development/script/code_editor.h"
#include "editor/dialogs/close_scene.h"
#include "editor/dialogs/file_manager.h"
#include "editor/ui/common.h"
#include "editor/ui/kit.h"
#include "editor/ui/font.h"
#include "editor/ui/icon_atlas.h"
#include "editor/ui/scrollbar.h"
#include "editor/ui/tabs.h"
#include "editor/ui/theme.h"
#include "filesystem/path_utils.h"
#include "filesystem/rebax_fs.h"
#include "project/current_project.h"
#include "platform/common/window.h"

#define MAX_DOCS 12
#define TOOLBAR_H 38
#define TAB_CTRL_W 30
#define BAR_ROW_H 34
#define QUICK_H 36
#define STATUS_H 26
#define MAX_CANDIDATES 40
#define POPUP_ROWS 8
#define POPUP_ROW_H 24
#define MAX_RENDER_BYTES 1200
#define TAB_WIDTH 4
#define FONT_MIN 9
#define FONT_MAX 30
#define FONT_DEFAULT 13
#define EXT_COUNT 12

static const char *default_extension(void) { return "c"; }

static const char *g_code_extensions[EXT_COUNT] = {
    "c", "h", "cpp", "hpp", "cc", "hh", "cxx", "hxx", "c++", "h++", "ipp", "inl"
};

typedef struct {
    code_buffer_t buf;
    size_t cursor;
    size_t anchor;
    int scroll_y;
    int scroll_x;
    int preferred_col;
    int crlf;
    int bom;
    char path[1024];
    char title[128];
    code_symbols_t symbols;
    unsigned symbols_revision;
    int symbols_valid;
    unsigned char *states;
    int states_capacity;
    unsigned states_revision;
    int states_valid;
    unsigned edit_tick;
    unsigned diag_revision;
    int diag_valid;
} doc_t;

typedef struct {
    window_texture_t *tex;
    int w, h;
    unsigned hash;
} line_slot_t;

typedef struct {
    int number;
    window_texture_t *tex;
    int w, h;
} number_slot_t;

typedef struct {
    int x, y, w, h;
    int tab_y, bar_y, bar_h, quick_y, quick_h, top, bottom, status_y;
    int gutter_w, text_x;
} layout_t;

static doc_t *g_docs[MAX_DOCS];
static int g_doc_count = 0;
static int g_doc_active = -1;
static int g_active = 0;
static int g_has_focus = 0;

static int g_font_px = FONT_DEFAULT;
static int g_line_h = FONT_DEFAULT + 9;
static int g_char_w32 = 0;

static line_slot_t *g_slots = NULL;
static int g_slot_count = 0;
static doc_t *g_slot_owner = NULL;
static number_slot_t g_numbers[256];

static ui_tabs_t g_doc_tabs;
static int g_tabs_ready = 0;
static char g_tab_labels[MAX_DOCS][160];

static char g_status[160] = "Ready";
static unsigned g_status_tick = 0;
static int g_view_w = 400, g_view_h = 300;
static int g_follow_cursor = 0;
static int g_matching_position = -1;
static int g_last_kind = 0;
static unsigned g_last_edit_tick = 0;

static doc_t *cur(void) { return g_doc_active >= 0 ? g_docs[g_doc_active] : NULL; }

static void set_status(const char *text) {
    snprintf(g_status, sizeof(g_status), "%s", tr(text ? text : "Ready"));
    g_status_tick = window_ticks();
}

static void numbers_reset(void) {
    for (int i = 0; i < 256; i++) {
        if (g_numbers[i].tex) window_destroy_texture(g_numbers[i].tex);
        memset(&g_numbers[i], 0, sizeof(g_numbers[i]));
    }
}

static void slots_reset(void) {
    for (int i = 0; i < g_slot_count; i++) if (g_slots[i].tex) window_destroy_texture(g_slots[i].tex);
    free(g_slots);
    g_slots = NULL;
    g_slot_count = 0;
    g_slot_owner = NULL;
}

static void slots_fit(int lines) {
    line_slot_t *grown;
    if (lines == g_slot_count) return;
    if (lines < g_slot_count) {
        for (int i = lines; i < g_slot_count; i++) if (g_slots[i].tex) window_destroy_texture(g_slots[i].tex);
        g_slot_count = lines;
        return;
    }
    grown = (line_slot_t *)realloc(g_slots, sizeof(line_slot_t) * (size_t)lines);
    if (grown == NULL) return;
    memset(grown + g_slot_count, 0, sizeof(line_slot_t) * (size_t)(lines - g_slot_count));
    g_slots = grown;
    g_slot_count = lines;
}

static void apply_font(int px) {
    static const char sample[] = "MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMM";
    if (px < FONT_MIN) px = FONT_MIN;
    if (px > FONT_MAX) px = FONT_MAX;
    g_font_px = px;
    g_line_h = px + 9;
    g_char_w32 = font_measure_text(sample, FONT_WEIGHT_MONO, px);
    if (g_char_w32 <= 0) g_char_w32 = px * 32 * 6 / 10;
    slots_reset();
    numbers_reset();
}

static int cols_px(int cols) { return cols * g_char_w32 / 32; }

static int is_word_char(int c) { return isalnum((unsigned char)c) || c == '_'; }

static unsigned hash_bytes(unsigned hash, const char *bytes, size_t count) {
    for (size_t i = 0; i < count; i++) hash = (hash ^ (unsigned char)bytes[i]) * 16777619u;
    return hash;
}

static void title_from_path(const char *path, char *out, size_t cap) {
    const char *slash = strrchr(path, '/');
    const char *backslash = strrchr(path, '\\');
    if (backslash && (!slash || backslash > slash)) slash = backslash;
    snprintf(out, cap, "%s", slash ? slash + 1 : path);
}

static doc_t *doc_create(void) {
    doc_t *doc = (doc_t *)calloc(1, sizeof(doc_t));
    if (doc == NULL) return NULL;
    code_buffer_init(&doc->buf);
    code_symbols_init(&doc->symbols);
    snprintf(doc->title, sizeof(doc->title), "script.%s", default_extension());
    return doc;
}

static void doc_destroy(doc_t *doc) {
    if (doc == NULL) return;
    if (g_slot_owner == doc) slots_reset();
    code_buffer_free(&doc->buf);
    code_symbols_free(&doc->symbols);
    free(doc->states);
    free(doc);
}

static int doc_dirty(const doc_t *doc) { return code_buffer_dirty(&doc->buf); }

static void switch_doc(int index) {
    if (index < 0 || index >= g_doc_count) return;
    if (index != g_doc_active) {
        g_doc_active = index;
        slots_reset();
        g_matching_position = -1;
        g_follow_cursor = 1;
        cur()->diag_valid = 0;
        cur()->symbols_valid = 0;
        cur()->states_valid = 0;
    }
}

static float g_metric_scale = 0.0f;

static int ensure_doc(void) {
    if (g_char_w32 <= 0 || g_metric_scale != font_get_scale()) {
        g_metric_scale = font_get_scale();
        apply_font(g_font_px);
    }
    if (g_doc_active >= 0) return 1;
    if (g_doc_count == 0) return 0;
    switch_doc(0);
    return g_doc_active >= 0;
}

static void ensure_states(doc_t *doc) {
    int lines = code_buffer_line_count(&doc->buf);
    int state = 0;
    if (doc->states_valid && doc->states_revision == doc->buf.revision) return;
    if (lines > doc->states_capacity) {
        int capacity = doc->states_capacity < 256 ? 256 : doc->states_capacity;
        unsigned char *grown;
        while (capacity < lines) capacity *= 2;
        grown = (unsigned char *)realloc(doc->states, (size_t)capacity);
        if (grown == NULL) return;
        doc->states = grown;
        doc->states_capacity = capacity;
    }
    for (int line = 0; line < lines; line++) {
        size_t start = code_buffer_line_start(&doc->buf, line), end = code_buffer_line_end(&doc->buf, line);
        doc->states[line] = (unsigned char)state;
        state = code_syntax_colorize(doc->buf.text + start, (int)(end - start), NULL, state, NULL, NULL);
    }
    doc->states_revision = doc->buf.revision;
    doc->states_valid = 1;
}

static void ensure_symbols(doc_t *doc) {
    if (doc->symbols_valid && doc->symbols_revision == doc->buf.revision) return;
    if (doc->symbols_valid && window_ticks() - doc->edit_tick < 250u) return;
    code_symbols_clear(&doc->symbols);
    code_symbols_scan(&doc->symbols, doc->buf.text, doc->buf.length, 0);
    code_symbols_finish(&doc->symbols);
    code_complete_refresh_headers(doc->buf.text, doc->buf.length, doc->path);
    doc->symbols_revision = doc->buf.revision;
    doc->symbols_valid = 1;
}

static void sel_range(const doc_t *doc, size_t *a, size_t *b) {
    *a = doc->anchor < doc->cursor ? doc->anchor : doc->cursor;
    *b = doc->anchor < doc->cursor ? doc->cursor : doc->anchor;
}

static int has_selection(const doc_t *doc) { return doc->anchor != doc->cursor; }

static void begin_group(int kind) {
    doc_t *doc = cur();
    unsigned now = window_ticks();
    if (kind == 0 || kind != g_last_kind || now - g_last_edit_tick > 800u) code_buffer_new_group(&doc->buf);
    g_last_kind = kind;
    g_last_edit_tick = now;
}

static void edit_done(void) {
    doc_t *doc = cur();
    doc->edit_tick = window_ticks();
    g_follow_cursor = 1;
    doc->preferred_col = -1;
}

static int replace_range(size_t pos, size_t remove, const char *text, size_t length, size_t cursor_after) {
    doc_t *doc = cur();
    if (!code_buffer_replace(&doc->buf, pos, remove, text, length, doc->cursor, cursor_after)) {
        set_status("File is too large for the editor");
        return 0;
    }
    if (cursor_after > doc->buf.length) cursor_after = doc->buf.length;
    doc->cursor = doc->anchor = cursor_after;
    edit_done();
    return 1;
}

static void insert_text(const char *text, size_t length) {
    doc_t *doc = cur();
    size_t a, b;
    sel_range(doc, &a, &b);
    replace_range(a, b - a, text, length, a + length);
}

static void delete_selection(void) {
    doc_t *doc = cur();
    size_t a, b;
    if (!has_selection(doc)) return;
    sel_range(doc, &a, &b);
    replace_range(a, b - a, NULL, 0, a);
}

static size_t line_indent_end(doc_t *doc, int line) {
    size_t p = code_buffer_line_start(&doc->buf, line), e = code_buffer_line_end(&doc->buf, line);
    while (p < e && (doc->buf.text[p] == ' ' || doc->buf.text[p] == '\t')) p++;
    return p;
}

static int cursor_line(doc_t *doc) { return code_buffer_line_of(&doc->buf, doc->cursor); }

static int visual_column(doc_t *doc, size_t pos) {
    int line = code_buffer_line_of(&doc->buf, pos);
    size_t p = code_buffer_line_start(&doc->buf, line);
    int col = 0;
    while (p < pos && p < doc->buf.length) {
        unsigned char c = (unsigned char)doc->buf.text[p];
        if (c == '\t') col += TAB_WIDTH - col % TAB_WIDTH;
        else if ((c & 0xC0) != 0x80) col++;
        p++;
    }
    return col;
}

static size_t position_for_column(doc_t *doc, int line, int column) {
    size_t p = code_buffer_line_start(&doc->buf, line), e = code_buffer_line_end(&doc->buf, line);
    int col = 0;
    while (p < e && col < column) {
        unsigned char c = (unsigned char)doc->buf.text[p];
        int step = c == '\t' ? TAB_WIDTH - col % TAB_WIDTH : 1;
        if (column <= col + step / 2) break;
        col += step;
        p = code_buffer_utf8_next(&doc->buf, p);
    }
    return p;
}

static size_t word_step(doc_t *doc, size_t position, int direction) {
    const char *t = doc->buf.text;
    if (direction < 0) {
        while (position > 0 && !is_word_char(t[position - 1])) position--;
        while (position > 0 && is_word_char(t[position - 1])) position--;
    } else {
        while (position < doc->buf.length && !is_word_char(t[position])) position++;
        while (position < doc->buf.length && is_word_char(t[position])) position++;
    }
    return position;
}

static void move_cursor_to(size_t position, int extend) {
    doc_t *doc = cur();
    if (position > doc->buf.length) position = doc->buf.length;
    doc->cursor = position;
    if (!extend) doc->anchor = position;
    doc->preferred_col = -1;
    g_follow_cursor = 1;
    g_last_kind = 0;
}

static void move_vertical(int delta, int extend) {
    doc_t *doc = cur();
    int line = cursor_line(doc), total = code_buffer_line_count(&doc->buf), target = line + delta;
    if (doc->preferred_col < 0) doc->preferred_col = visual_column(doc, doc->cursor);
    if (target < 0) { doc->cursor = 0; if (!extend) doc->anchor = 0; g_follow_cursor = 1; return; }
    if (target >= total) { doc->cursor = doc->buf.length; if (!extend) doc->anchor = doc->cursor; g_follow_cursor = 1; return; }
    doc->cursor = position_for_column(doc, target, doc->preferred_col);
    if (!extend) doc->anchor = doc->cursor;
    g_follow_cursor = 1;
    g_last_kind = 0;
}

static char closing_pair(char c) {
    switch (c) {
        case '(': return ')';
        case '[': return ']';
        case '{': return '}';
        case '"': return '"';
        case '\'': return '\'';
        default: return 0;
    }
}

static void line_indent_text(doc_t *doc, int line, char *out, size_t cap) {
    size_t s = code_buffer_line_start(&doc->buf, line), e = line_indent_end(doc, line);
    size_t n = e - s;
    if (n >= cap) n = cap - 1;
    memcpy(out, doc->buf.text + s, n);
    out[n] = '\0';
}

static void dedent_closing_brace(void) {
    doc_t *doc = cur();
    size_t brace = doc->cursor - 1, line_start, p, depth = 0;
    int line = code_buffer_line_of(&doc->buf, brace);
    char indent[128];
    line_start = code_buffer_line_start(&doc->buf, line);
    for (p = line_start; p < brace; p++) if (doc->buf.text[p] != ' ' && doc->buf.text[p] != '\t') return;
    p = brace;
    while (p > 0) {
        p--;
        if (doc->buf.text[p] == '}') depth++;
        else if (doc->buf.text[p] == '{') { if (depth == 0) break; depth--; }
        if (p == 0) return;
    }
    if (doc->buf.text[p] != '{') return;
    line_indent_text(doc, code_buffer_line_of(&doc->buf, p), indent, sizeof(indent));
    replace_range(line_start, brace - line_start, indent, strlen(indent), line_start + strlen(indent) + 1);
}

static void type_text(const char *typed) {
    doc_t *doc = cur();
    char c = typed[0];
    int single = typed[1] == '\0';
    char next = doc->cursor < doc->buf.length ? doc->buf.text[doc->cursor] : '\0';
    char prev = doc->cursor > 0 ? doc->buf.text[doc->cursor - 1] : '\0';
    char close = single ? closing_pair(c) : 0;
    if (single && !has_selection(doc) && next == c && (c == ')' || c == ']' || c == '}' || c == '"' || c == '\'')) {
        { int kind = g_last_kind; move_cursor_to(doc->cursor + 1, 0); g_last_kind = kind; }
        return;
    }
    if (close && has_selection(doc)) {
        size_t a, b;
        char *wrapped;
        sel_range(doc, &a, &b);
        wrapped = (char *)malloc(b - a + 3);
        if (wrapped == NULL) return;
        wrapped[0] = c;
        memcpy(wrapped + 1, doc->buf.text + a, b - a);
        wrapped[b - a + 1] = close;
        replace_range(a, b - a, wrapped, b - a + 2, a + 1);
        free(wrapped);
        doc->anchor = a + 1;
        doc->cursor = a + 1 + (b - a);
        return;
    }
    if (close && (c != '"' && c != '\'' ? 1 : (!is_word_char(prev) && !is_word_char(next) && prev != c))) {
        char pair[2] = { c, close };
        replace_range(doc->cursor, 0, pair, 2, doc->cursor + 1);
        return;
    }
    insert_text(typed, strlen(typed));
    if (single && c == '}') dedent_closing_brace();
}

static int line_starts_with_word(const char *text, size_t length, const char *word) {
    size_t n = strlen(word), i = 0;
    while (i < length && (text[i] == ' ' || text[i] == '\t')) i++;
    return length - i >= n && strncmp(text + i, word, n) == 0 && (length - i == n || !is_word_char(text[i + n]));
}

static void smart_enter(int above, int below) {
    doc_t *doc = cur();
    int line = cursor_line(doc);
    size_t start = code_buffer_line_start(&doc->buf, line), end = code_buffer_line_end(&doc->buf, line);
    char indent[160], insert[400];
    size_t n = 0, ilen;
    line_indent_text(doc, line, indent, sizeof(indent));
    ilen = strlen(indent);
    if (below) {
        insert[n++] = '\n';
        memcpy(insert + n, indent, ilen);
        n += ilen;
        replace_range(end, 0, insert, n, end + n);
        return;
    }
    if (above) {
        memcpy(insert, indent, ilen);
        n = ilen;
        insert[n++] = '\n';
        replace_range(start, 0, insert, n, start + ilen);
        return;
    }
    {
        size_t cursor = doc->cursor;
        const char *text;
        size_t before;
        int opens, between, case_label, in_comment, comment_start;
        if (has_selection(doc)) { delete_selection(); cursor = doc->cursor; if (cursor < start) return; }
        text = doc->buf.text;
        before = cursor - start;
        if (ilen > before) ilen = before;
        {
            size_t t = cursor;
            while (t > start && (text[t - 1] == ' ' || text[t - 1] == '\t')) t--;
            opens = t > start && text[t - 1] == '{';
            case_label = t > start && text[t - 1] == ':' &&
                         (line_starts_with_word(text + start, t - start, "case") || line_starts_with_word(text + start, t - start, "default"));
        }
        between = opens && cursor < doc->buf.length && text[cursor] == '}';
        {
            size_t p = start;
            while (p < cursor && (text[p] == ' ' || text[p] == '\t')) p++;
            comment_start = cursor - p >= 2 && text[p] == '/' && text[p + 1] == '*' && !memchr(text + p + 2, '/', cursor - p - 2);
            in_comment = cursor - p >= 1 && text[p] == '*' && !(cursor - p >= 2 && text[p + 1] == '/');
        }
        n = 0;
        insert[n++] = '\n';
        memcpy(insert + n, text + start, ilen);
        n += ilen;
        if (comment_start) { memcpy(insert + n, " * ", 3); n += 3; }
        else if (in_comment) { memcpy(insert + n, "* ", 2); n += 2; }
        if (opens || case_label) { memcpy(insert + n, "    ", 4); n += 4; }
        if (between) {
            size_t caret = n;
            insert[n++] = '\n';
            memcpy(insert + n, text + start, ilen);
            n += ilen;
            replace_range(cursor, 0, insert, n, cursor + caret);
            return;
        }
        replace_range(cursor, 0, insert, n, cursor + n);
    }
}

static void smart_backspace(int word) {
    doc_t *doc = cur();
    size_t start, width, prev;
    char before, after;
    if (has_selection(doc)) { delete_selection(); return; }
    if (doc->cursor == 0) return;
    if (word) {
        size_t target = word_step(doc, doc->cursor, -1);
        replace_range(target, doc->cursor - target, NULL, 0, target);
        return;
    }
    before = doc->buf.text[doc->cursor - 1];
    after = doc->cursor < doc->buf.length ? doc->buf.text[doc->cursor] : '\0';
    if (after && closing_pair(before) == after) { replace_range(doc->cursor - 1, 2, NULL, 0, doc->cursor - 1); return; }
    start = code_buffer_line_start(&doc->buf, cursor_line(doc));
    width = doc->cursor - start;
    if (width >= TAB_WIDTH && width % TAB_WIDTH == 0) {
        size_t i;
        for (i = start; i < doc->cursor; i++) if (doc->buf.text[i] != ' ') break;
        if (i == doc->cursor) { replace_range(doc->cursor - TAB_WIDTH, TAB_WIDTH, NULL, 0, doc->cursor - TAB_WIDTH); return; }
    }
    prev = code_buffer_utf8_prev(&doc->buf, doc->cursor);
    replace_range(prev, doc->cursor - prev, NULL, 0, prev);
}

static void delete_forward(int word) {
    doc_t *doc = cur();
    size_t next;
    if (has_selection(doc)) { delete_selection(); return; }
    if (doc->cursor >= doc->buf.length) return;
    next = word ? word_step(doc, doc->cursor, 1) : code_buffer_utf8_next(&doc->buf, doc->cursor);
    replace_range(doc->cursor, next - doc->cursor, NULL, 0, doc->cursor);
}

static int selection_spans_lines(doc_t *doc) {
    size_t a, b;
    sel_range(doc, &a, &b);
    for (size_t i = a; i < b; i++) if (doc->buf.text[i] == '\n') return 1;
    return 0;
}

static void transform_lines(int mode) {
    doc_t *doc = cur();
    size_t a, b, first, last, n = 0, old_length;
    int first_line, last_line, multi, min_indent = 100000, uncomment = 1, any = 0;
    char *out;
    sel_range(doc, &a, &b);
    if (b > a && doc->buf.text[b - 1] == '\n') b--;
    first_line = code_buffer_line_of(&doc->buf, a);
    last_line = code_buffer_line_of(&doc->buf, b);
    first = code_buffer_line_start(&doc->buf, first_line);
    last = code_buffer_line_end(&doc->buf, last_line);
    old_length = last - first;
    multi = last_line > first_line;
    out = (char *)malloc(old_length * 2 + (size_t)(last_line - first_line + 1) * 8 + 16);
    if (out == NULL) return;
    for (int line = first_line; line <= last_line; line++) {
        size_t s = code_buffer_line_start(&doc->buf, line), e = code_buffer_line_end(&doc->buf, line), q = line_indent_end(doc, line);
        if (q >= e) continue;
        any = 1;
        if ((int)(q - s) < min_indent) min_indent = (int)(q - s);
        if (!(q + 1 < e && doc->buf.text[q] == '/' && doc->buf.text[q + 1] == '/')) uncomment = 0;
    }
    if (!any) { free(out); return; }
    for (int line = first_line; line <= last_line; line++) {
        size_t s = code_buffer_line_start(&doc->buf, line), e = code_buffer_line_end(&doc->buf, line), q = line_indent_end(doc, line);
        const char *t = doc->buf.text;
        if (mode == 0) {
            if (e > s) { memcpy(out + n, "    ", 4); n += 4; }
            memcpy(out + n, t + s, e - s); n += e - s;
        } else if (mode == 1) {
            size_t drop = 0;
            if (s < e && t[s] == '\t') drop = 1;
            else while (drop < TAB_WIDTH && s + drop < e && t[s + drop] == ' ') drop++;
            memcpy(out + n, t + s + drop, e - s - drop); n += e - s - drop;
        } else if (q >= e) {
            memcpy(out + n, t + s, e - s); n += e - s;
        } else if (uncomment) {
            size_t skip = 2;
            memcpy(out + n, t + s, q - s); n += q - s;
            if (q + 2 < e && t[q + 2] == ' ') skip = 3;
            memcpy(out + n, t + q + skip, e - q - skip); n += e - q - skip;
        } else {
            size_t at = s + (size_t)min_indent;
            memcpy(out + n, t + s, at - s); n += at - s;
            memcpy(out + n, "// ", 3); n += 3;
            memcpy(out + n, t + at, e - at); n += e - at;
        }
        if (line < last_line) out[n++] = '\n';
    }
    {
        size_t cursor_before = doc->cursor;
        long delta = (long)n - (long)old_length;
        begin_group(0);
        replace_range(first, old_length, out, n, first + n);
        if (multi || has_selection(doc) || a != b) {
            doc->anchor = first;
            doc->cursor = first + n;
        } else {
            long moved = (long)cursor_before + delta;
            if (moved < (long)first) moved = (long)first;
            if (moved > (long)(first + n)) moved = (long)(first + n);
            doc->cursor = doc->anchor = (size_t)moved;
        }
    }
    free(out);
}

static void duplicate_lines(void) {
    doc_t *doc = cur();
    size_t a, b;
    sel_range(doc, &a, &b);
    begin_group(0);
    if (a != b) {
        char *copy = (char *)malloc(b - a);
        if (copy == NULL) return;
        memcpy(copy, doc->buf.text + a, b - a);
        replace_range(b, 0, copy, b - a, b + (b - a));
        doc->anchor = b;
        free(copy);
        return;
    }
    {
        int line = cursor_line(doc);
        size_t s = code_buffer_line_start(&doc->buf, line), e = code_buffer_line_end(&doc->buf, line);
        size_t column = doc->cursor - s;
        char *copy = (char *)malloc(e - s + 2);
        if (copy == NULL) return;
        copy[0] = '\n';
        memcpy(copy + 1, doc->buf.text + s, e - s);
        replace_range(e, 0, copy, e - s + 1, e + 1 + column);
        free(copy);
    }
}

static void delete_lines(void) {
    doc_t *doc = cur();
    size_t a, b, s, e;
    int first, last;
    sel_range(doc, &a, &b);
    if (b > a && doc->buf.text[b - 1] == '\n') b--;
    first = code_buffer_line_of(&doc->buf, a);
    last = code_buffer_line_of(&doc->buf, b);
    s = code_buffer_line_start(&doc->buf, first);
    e = code_buffer_line_end(&doc->buf, last);
    begin_group(0);
    if (e < doc->buf.length) e++;
    else if (s > 0) s--;
    replace_range(s, e - s, NULL, 0, s);
}

static void move_lines(int direction) {
    doc_t *doc = cur();
    size_t a, b, first, last_end, other_start, other_end, region_start, region_end, block_len, other_len;
    int first_line, last_line, total = code_buffer_line_count(&doc->buf);
    char *out;
    long delta;
    sel_range(doc, &a, &b);
    if (b > a && doc->buf.text[b - 1] == '\n') b--;
    first_line = code_buffer_line_of(&doc->buf, a);
    last_line = code_buffer_line_of(&doc->buf, b);
    if ((direction < 0 && first_line == 0) || (direction > 0 && last_line + 1 >= total)) return;
    first = code_buffer_line_start(&doc->buf, first_line);
    last_end = code_buffer_line_end(&doc->buf, last_line);
    block_len = last_end - first;
    if (direction < 0) {
        other_start = code_buffer_line_start(&doc->buf, first_line - 1);
        other_end = code_buffer_line_end(&doc->buf, first_line - 1);
        region_start = other_start;
        region_end = last_end;
    } else {
        other_start = code_buffer_line_start(&doc->buf, last_line + 1);
        other_end = code_buffer_line_end(&doc->buf, last_line + 1);
        region_start = first;
        region_end = other_end;
    }
    other_len = other_end - other_start;
    out = (char *)malloc(block_len + other_len + 2);
    if (out == NULL) return;
    if (direction < 0) {
        memcpy(out, doc->buf.text + first, block_len);
        out[block_len] = '\n';
        memcpy(out + block_len + 1, doc->buf.text + other_start, other_len);
        delta = -(long)(other_len + 1);
    } else {
        memcpy(out, doc->buf.text + other_start, other_len);
        out[other_len] = '\n';
        memcpy(out + other_len + 1, doc->buf.text + first, block_len);
        delta = (long)(other_len + 1);
    }
    {
        size_t cursor_after = (size_t)((long)doc->cursor + delta), anchor_after = (size_t)((long)doc->anchor + delta);
        begin_group(0);
        replace_range(region_start, region_end - region_start, out, block_len + other_len + 1, cursor_after);
        doc->anchor = anchor_after;
        doc->cursor = cursor_after;
    }
    free(out);
}

static void select_line(void) {
    doc_t *doc = cur();
    size_t a, b;
    int first, last, total;
    sel_range(doc, &a, &b);
    first = code_buffer_line_of(&doc->buf, a);
    last = code_buffer_line_of(&doc->buf, b);
    total = code_buffer_line_count(&doc->buf);
    doc->anchor = code_buffer_line_start(&doc->buf, first);
    doc->cursor = last + 1 < total ? code_buffer_line_start(&doc->buf, last + 1) : doc->buf.length;
    g_follow_cursor = 1;
    g_last_kind = 0;
}

static void copy_selection(int cut) {
    doc_t *doc = cur();
    size_t a, b;
    char *clip;
    sel_range(doc, &a, &b);
    if (a == b) {
        int line = cursor_line(doc);
        a = code_buffer_line_start(&doc->buf, line);
        b = code_buffer_line_end(&doc->buf, line);
        if (b < doc->buf.length) b++;
        if (a == b) return;
        clip = (char *)malloc(b - a + 1);
        if (clip == NULL) return;
        memcpy(clip, doc->buf.text + a, b - a);
        clip[b - a] = '\0';
        window_set_clipboard_text(clip);
        free(clip);
        if (cut) { begin_group(0); replace_range(a, b - a, NULL, 0, a); }
        return;
    }
    clip = (char *)malloc(b - a + 1);
    if (clip == NULL) return;
    memcpy(clip, doc->buf.text + a, b - a);
    clip[b - a] = '\0';
    window_set_clipboard_text(clip);
    free(clip);
    if (cut) { begin_group(0); delete_selection(); }
}

static void paste_clipboard(void) {
    char *clip = window_get_clipboard_text();
    size_t n = 0;
    if (clip == NULL) return;
    for (size_t i = 0; clip[i] != '\0'; i++) {
        if (clip[i] == '\r') { if (clip[i + 1] == '\n') continue; clip[n++] = '\n'; continue; }
        clip[n++] = clip[i];
    }
    clip[n] = '\0';
    begin_group(0);
    insert_text(clip, n);
    free(clip);
}

static void do_undo(void) {
    doc_t *doc = cur();
    size_t cursor = doc->cursor;
    if (code_buffer_undo(&doc->buf, &cursor)) { doc->cursor = doc->anchor = cursor; edit_done(); g_last_kind = 0; }
}

static void do_redo(void) {
    doc_t *doc = cur();
    size_t cursor = doc->cursor;
    if (code_buffer_redo(&doc->buf, &cursor)) { doc->cursor = doc->anchor = cursor; edit_done(); g_last_kind = 0; }
}

static void update_matching_bracket(void) {
    doc_t *doc = cur();
    const char *t = doc->buf.text;
    size_t at, p;
    char open, close;
    int direction, depth = 0;
    g_matching_position = -1;
    if (doc->cursor == 0 || has_selection(doc)) return;
    at = doc->cursor - 1;
    if (at >= doc->buf.length) return;
    open = t[at];
    if (open == '(') { close = ')'; direction = 1; }
    else if (open == '[') { close = ']'; direction = 1; }
    else if (open == '{') { close = '}'; direction = 1; }
    else if (open == ')') { close = '('; direction = -1; }
    else if (open == ']') { close = '['; direction = -1; }
    else if (open == '}') { close = '{'; direction = -1; }
    else return;
    p = at;
    for (size_t steps = 0; steps < 60000; steps++) {
        if (direction > 0 ? p + 1 >= doc->buf.length : p == 0) return;
        p = direction > 0 ? p + 1 : p - 1;
        if (t[p] == open) depth++;
        else if (t[p] == close) { if (depth == 0) { g_matching_position = (int)p; return; } depth--; }
    }
}

static int in_comment_or_string(doc_t *doc, size_t pos) {
    int line = code_buffer_line_of(&doc->buf, pos);
    size_t i = code_buffer_line_start(&doc->buf, line);
    const char *t = doc->buf.text;
    int block;
    ensure_states(doc);
    block = doc->states_valid && (doc->states[line] & CODE_STATE_BLOCK_COMMENT);
    while (i < pos) {
        if (block) {
            if (t[i] == '*' && i + 1 < pos && t[i + 1] == '/') { block = 0; i += 2; continue; }
            i++;
            continue;
        }
        if (t[i] == '/' && i + 1 < doc->buf.length && t[i + 1] == '/') return 1;
        if (t[i] == '/' && i + 1 < doc->buf.length && t[i + 1] == '*') { block = 1; i += 2; continue; }
        if (t[i] == '"' || t[i] == '\'') {
            char quote = t[i++];
            while (i < pos && t[i] != quote) { if (t[i] == '\\') i++; i++; }
            if (i >= pos) return 2;
            i++;
            continue;
        }
        i++;
    }
    return block ? 1 : 0;
}

static code_candidate_t g_cand[MAX_CANDIDATES];
static int g_cand_count = 0, g_cand_sel = 0, g_cand_scroll = 0;
static size_t g_cand_start = 0;
static char g_sig_name[64], g_sig_text[260];
static int g_sig_param = 0, g_sig_valid = 0;
static size_t g_sig_cursor = (size_t)-1;
static unsigned g_sig_revision = 0;

static void completion_close(void) { g_cand_count = 0; g_cand_sel = 0; g_cand_scroll = 0; }

static void completion_refresh(int force) {
    doc_t *doc = cur();
    const char *t = doc->buf.text;
    size_t s = doc->cursor;
    int prefix_length, member = 0, line;
    size_t line_start;
    if (has_selection(doc)) { completion_close(); return; }
    ensure_symbols(doc);
    line = cursor_line(doc);
    line_start = code_buffer_line_start(&doc->buf, line);
    {
        size_t p = line_start;
        while (p < doc->cursor && (t[p] == ' ' || t[p] == '\t')) p++;
        if (p < doc->cursor && t[p] == '#') {
            p++;
            while (p < doc->cursor && (t[p] == ' ' || t[p] == '\t')) p++;
            if (doc->cursor - p >= 7 && strncmp(t + p, "include", 7) == 0) {
                size_t q = p + 7;
                while (q < doc->cursor && (t[q] == ' ' || t[q] == '\t')) q++;
                if (q < doc->cursor && (t[q] == '<' || t[q] == '"')) {
                    size_t path_start = q + 1;
                    int ok = 1;
                    for (size_t k = path_start; k < doc->cursor; k++) if (t[k] == '>' || t[k] == '"') { ok = 0; break; }
                    if (ok && doc->cursor - path_start < 100) {
                        g_cand_count = code_complete_query_include(t + path_start, (int)(doc->cursor - path_start), g_cand, MAX_CANDIDATES);
                        g_cand_start = path_start;
                        g_cand_sel = g_cand_scroll = 0;
                        return;
                    }
                }
            }
        }
    }
    while (s > 0 && is_word_char(t[s - 1])) s--;
    prefix_length = (int)(doc->cursor - s);
    if (in_comment_or_string(doc, doc->cursor)) { completion_close(); return; }
    if (s >= 1 && t[s - 1] == '.') member = 1;
    else if (s >= 2 && t[s - 1] == '>' && t[s - 2] == '-') member = 1;
    if (prefix_length >= 60 || (prefix_length > 0 && isdigit((unsigned char)t[s]))) { completion_close(); return; }
    if (!force && prefix_length < 2 && !member) { completion_close(); return; }
    if (!force && prefix_length == 0 && !member) { completion_close(); return; }
    g_cand_count = code_complete_query(t + s, prefix_length, &doc->symbols, t, doc->buf.length, s, member, g_cand, MAX_CANDIDATES);
    g_cand_start = s;
    g_cand_sel = g_cand_scroll = 0;
}

static void completion_accept(int index) {
    doc_t *doc = cur();
    code_candidate_t cand;
    char insert[420], indent[160];
    size_t n, cursor_after, end = doc->cursor;
    int line;
    if (index < 0 || index >= g_cand_count) return;
    cand = g_cand[index];
    if (g_cand_start > end) { completion_close(); return; }
    n = 0;
    if (cand.kind == CODE_CANDIDATE_SNIPPET) {
        line = cursor_line(doc);
        line_indent_text(doc, line, indent, sizeof(indent));
        {
            size_t ilen = strlen(indent);
            size_t cursor_mark = (size_t)-1;
            for (const char *p = cand.insert; *p && n + ilen + 8 < sizeof(insert); p++) {
                if (p[0] == '$' && p[1] == '0') { cursor_mark = n; p++; continue; }
                insert[n++] = *p;
                if (*p == '\n') { memcpy(insert + n, indent, ilen); n += ilen; }
            }
            insert[n] = '\0';
            cursor_after = g_cand_start + (cursor_mark == (size_t)-1 ? n : cursor_mark);
        }
    } else if (cand.kind == CODE_CANDIDATE_FILE) {
        char delimiter = g_cand_start > 0 && doc->buf.text[g_cand_start - 1] == '<' ? '>' : '"';
        size_t ln = strlen(cand.insert);
        memcpy(insert, cand.insert, ln);
        n = ln;
        if (cand.insert[ln - 1] != '/' && !(end < doc->buf.length && doc->buf.text[end] == delimiter)) insert[n++] = delimiter;
        cursor_after = g_cand_start + n;
    } else {
        size_t ln = strlen(cand.insert);
        int function_like = cand.kind == CODE_CANDIDATE_FUNCTION;
        const char *open;
        if (cand.kind == CODE_CANDIDATE_MACRO && strncmp(cand.detail, cand.label, strlen(cand.label)) == 0 && cand.detail[strlen(cand.label)] == '(') function_like = 1;
        memcpy(insert, cand.insert, ln);
        n = ln;
        cursor_after = g_cand_start + n;
        if (function_like && !(end < doc->buf.length && doc->buf.text[end] == '(')) {
            int empty = 0;
            open = strstr(cand.detail, cand.label);
            if (open != NULL) {
                open = strchr(open, '(');
                if (open != NULL) empty = strncmp(open, "()", 2) == 0 || strncmp(open, "(void)", 6) == 0;
            }
            insert[n++] = '(';
            insert[n++] = ')';
            cursor_after = g_cand_start + (empty ? n : n - 1);
        }
    }
    begin_group(0);
    replace_range(g_cand_start, end - g_cand_start, insert, n, cursor_after);
    completion_close();
    g_last_kind = 0;
    if (cand.kind == CODE_CANDIDATE_FILE && cand.insert[strlen(cand.insert) - 1] == '/') completion_refresh(1);
}

static void signature_refresh(void) {
    doc_t *doc = cur();
    if (doc->cursor == g_sig_cursor && doc->buf.revision == g_sig_revision) return;
    g_sig_cursor = doc->cursor;
    g_sig_revision = doc->buf.revision;
    g_sig_valid = !has_selection(doc) && code_complete_signature(&doc->symbols, doc->buf.text, doc->cursor,
                                                                 g_sig_name, sizeof(g_sig_name), g_sig_text, sizeof(g_sig_text), &g_sig_param);
}

static int doc_index(const doc_t *doc) {
    for (int i = 0; i < g_doc_count; i++) if (g_docs[i] == doc) return i;
    return -1;
}

static int load_doc(doc_t *doc, const char *path) {
    FILE *file = fopen(path, "rb");
    long size;
    char *data;
    size_t length, start = 0, crlf = 0, lf = 0, out = 0;
    if (file == NULL) { set_status("Could not open file"); return 0; }
    fseek(file, 0, SEEK_END);
    size = ftell(file);
    fseek(file, 0, SEEK_SET);
    if (size < 0 || size > 15 * 1024 * 1024) { fclose(file); set_status("File is too large for the editor"); return 0; }
    data = (char *)malloc((size_t)size + 1);
    if (data == NULL) { fclose(file); return 0; }
    length = fread(data, 1, (size_t)size, file);
    fclose(file);
    data[length] = '\0';
    if (memchr(data, 0, length) != NULL) { free(data); set_status("Binary files cannot be edited"); return 0; }
    doc->bom = 0;
    if (length >= 3 && (unsigned char)data[0] == 0xEF && (unsigned char)data[1] == 0xBB && (unsigned char)data[2] == 0xBF) { start = 3; doc->bom = 1; }
    for (size_t i = start; i < length; i++) if (data[i] == '\n') { if (i > start && data[i - 1] == '\r') crlf++; else lf++; }
    doc->crlf = crlf > 0 && crlf >= lf;
    if (doc->crlf) {
        for (size_t i = start; i < length; i++) {
            if (data[i] == '\r' && i + 1 < length && data[i + 1] == '\n') continue;
            data[start + out++] = data[i];
        }
        length = start + out;
    }
    if (!code_buffer_set_text(&doc->buf, data + start, length - start)) { free(data); set_status("File is too large for the editor"); return 0; }
    free(data);
    doc->cursor = doc->anchor = 0;
    doc->scroll_x = doc->scroll_y = 0;
    doc->preferred_col = -1;
    snprintf(doc->path, sizeof(doc->path), "%s", path);
    title_from_path(path, doc->title, sizeof(doc->title));
    doc->symbols_valid = doc->states_valid = doc->diag_valid = 0;
    return 1;
}

static int save_doc(doc_t *doc, const char *path) {
    size_t extra = doc->bom ? 3 : 0, newlines = 0, n = 0;
    char *out;
    int ok;
    if (doc->crlf) for (size_t i = 0; i < doc->buf.length; i++) if (doc->buf.text[i] == '\n') newlines++;
    out = (char *)malloc(doc->buf.length + newlines + extra + 1);
    if (out == NULL) return 0;
    if (doc->bom) { out[n++] = (char)0xEF; out[n++] = (char)0xBB; out[n++] = (char)0xBF; }
    for (size_t i = 0; i < doc->buf.length; i++) {
        if (doc->crlf && doc->buf.text[i] == '\n') out[n++] = '\r';
        out[n++] = doc->buf.text[i];
    }
    ok = rebax_fs_write_atomic(path, out, n);
    free(out);
    if (!ok) { set_status("Could not save file"); return 0; }
    snprintf(doc->path, sizeof(doc->path), "%s", path);
    title_from_path(path, doc->title, sizeof(doc->title));
    code_buffer_mark_saved(&doc->buf);
    doc->symbols_valid = 0;
    set_status("Saved");
    if (doc == cur()) {
        diagnostics_submit(doc->path, doc->title, doc->buf.text, doc->buf.length);
        diagnostics_check_now();
        doc->diag_revision = doc->buf.revision;
        doc->diag_valid = 1;
    }
    return 1;
}

static void on_open_file(const char *path, void *unused) {
    (void)unused;
    if (path) code_editor_open_path(path);
}

static doc_t *g_save_target = NULL;
static int g_save_then_close = 0;

static void remove_doc(int index);

static void on_save_file(const char *path, void *unused) {
    doc_t *target = g_save_target;
    int close_after = g_save_then_close;
    (void)unused;
    g_save_target = NULL;
    g_save_then_close = 0;
    if (path && target != NULL && doc_index(target) >= 0 && save_doc(target, path) && close_after) remove_doc(doc_index(target));
}

static int source_file_exists(const char *name) {
    char path[1200];
    const char *project = current_project_get_path();
    if (project == NULL) return 0;
    snprintf(path, sizeof(path), "%s/source", project);
    path_utils_join(path, (int)sizeof(path), path, name);
    return rebax_fs_exists(path);
}

static void open_save_dialog(doc_t *doc, int close_after) {
    char name[160];
    window_stop_text_input();
    g_save_target = doc;
    g_save_then_close = close_after;
    snprintf(name, sizeof(name), "%s", doc->title);
    if (doc->path[0] == '\0') {
        for (int number = 2; source_file_exists(name) && number < 1000; number++)
            snprintf(name, sizeof(name), "script-%d.%s", number, default_extension());
    }
    file_manager_open_save(FILE_MANAGER_ROOT_SOURCE, name, on_save_file, NULL);
}

static void open_file_dialog(void) {
    window_stop_text_input();
    file_manager_open(FILE_MANAGER_ROOT_SOURCE, FILE_MANAGER_MODE_PICK_FILE, g_code_extensions, EXT_COUNT, on_open_file, NULL);
}

static void save_active(int save_as) {
    doc_t *doc = cur();
    if (doc == NULL) return;
    if (doc->path[0] != '\0' && !save_as) save_doc(doc, doc->path);
    else open_save_dialog(doc, 0);
}

static int script_name_taken(const char *name) {
    for (int i = 0; i < g_doc_count; i++) if (strcmp(g_docs[i]->title, name) == 0) return 1;
    return source_file_exists(name);
}

static void unique_script_name(char *out, size_t cap) {
    for (int number = 1;; number++) {
        if (number == 1) snprintf(out, cap, "script.%s", default_extension());
        else snprintf(out, cap, "script-%d.%s", number, default_extension());
        if (!script_name_taken(out)) return;
    }
}

static void new_doc(void) {
    doc_t *doc;
    char title[128];
    if (g_doc_count >= MAX_DOCS) { set_status("Too many open files"); return; }
    unique_script_name(title, sizeof(title));
    doc = doc_create();
    if (doc == NULL) return;
    snprintf(doc->title, sizeof(doc->title), "%s", title);
    g_docs[g_doc_count++] = doc;
    switch_doc(g_doc_count - 1);
    g_active = 1;
    set_status("New script");
}

static void remove_doc(int index) {
    doc_t *doc;
    if (index < 0 || index >= g_doc_count) return;
    doc = g_docs[index];
    if (index == g_doc_active) { slots_reset(); completion_close(); }
    doc_destroy(doc);
    memmove(&g_docs[index], &g_docs[index + 1], sizeof(g_docs[0]) * (size_t)(g_doc_count - index - 1));
    g_doc_count--;
    if (g_doc_count == 0) { g_doc_active = -1; g_has_focus = 0; }
    else if (g_doc_active > index || g_doc_active >= g_doc_count) { g_doc_active = g_doc_active > index ? g_doc_active - 1 : g_doc_count - 1; }
    else if (g_doc_active == index) g_doc_active = index < g_doc_count ? index : g_doc_count - 1;
    if (g_doc_active >= 0) {
        cur()->symbols_valid = cur()->states_valid = cur()->diag_valid = 0;
        slots_reset();
    }
}

static void close_doc(int index) {
    if (index < 0 || index >= g_doc_count) return;
    if (doc_dirty(g_docs[index])) {
        switch_doc(index);
        completion_close();
        window_stop_text_input();
        close_scene_dialog_open(CLOSE_SCENE_TARGET_SCRIPT, index);
        return;
    }
    remove_doc(index);
}

static void goto_position(size_t position) {
    doc_t *doc = cur();
    if (position > doc->buf.length) position = doc->buf.length;
    doc->cursor = doc->anchor = position;
    g_follow_cursor = 1;
    g_last_kind = 0;
}

static int g_bar_mode = 0;
static int g_field = 0;
static char g_find[128], g_replace[128], g_goto[24];
static int g_opt_case = 0, g_opt_word = 0;
static int g_match_count = 0, g_match_index = 0;
static unsigned g_match_revision = 0xFFFFFFFFu;
static int g_match_opts = -1;
static size_t g_match_cursor = (size_t)-1;
static char g_match_key[128];

static int bar_height(void) { return g_bar_mode == 0 ? 0 : (g_bar_mode == 2 ? BAR_ROW_H * 2 : BAR_ROW_H); }

static void matches_refresh(void) {
    doc_t *doc = cur();
    size_t a, b;
    int opts = (g_opt_case ? 1 : 0) | (g_opt_word ? 2 : 0);
    sel_range(doc, &a, &b);
    if (g_match_revision == doc->buf.revision && g_match_opts == opts && g_match_cursor == a && strcmp(g_match_key, g_find) == 0) return;
    g_match_revision = doc->buf.revision;
    g_match_opts = opts;
    g_match_cursor = a;
    snprintf(g_match_key, sizeof(g_match_key), "%s", g_find);
    g_match_count = code_buffer_count_matches(&doc->buf, g_find, strlen(g_find), g_opt_case, g_opt_word, a, &g_match_index);
    if (a == b || g_match_count == 0) g_match_index = g_match_count == 0 ? 0 : g_match_index;
}

static int find_step(int forward, int include_current) {
    doc_t *doc = cur();
    size_t a, b, from, flen = strlen(g_find);
    long pos;
    if (flen == 0) return 0;
    sel_range(doc, &a, &b);
    from = forward ? (include_current ? a : b) : a;
    pos = code_buffer_find(&doc->buf, g_find, flen, from, forward, g_opt_case, g_opt_word, 1);
    if (pos < 0) { set_status("No results"); return 0; }
    if ((forward && (size_t)pos < from) || (!forward && (size_t)pos >= from)) set_status("Search wrapped around");
    doc->anchor = (size_t)pos;
    doc->cursor = (size_t)pos + flen;
    g_follow_cursor = 1;
    g_last_kind = 0;
    return 1;
}

static void open_bar(int mode) {
    doc_t *doc = cur();
    size_t a, b;
    sel_range(doc, &a, &b);
    if (mode != 3 && a != b && b - a < sizeof(g_find) && !memchr(doc->buf.text + a, '\n', b - a)) {
        memcpy(g_find, doc->buf.text + a, b - a);
        g_find[b - a] = '\0';
    }
    g_bar_mode = mode;
    g_field = mode == 3 ? 3 : 1;
    if (mode == 3) g_goto[0] = '\0';
    g_match_revision = 0xFFFFFFFFu;
    completion_close();
    g_has_focus = 1;
}

static void close_bar(void) {
    g_bar_mode = 0;
    g_field = 0;
}

static void goto_apply(void) {
    doc_t *doc = cur();
    int line = atoi(g_goto), column = 1;
    const char *colon = strchr(g_goto, ':');
    int total = code_buffer_line_count(&doc->buf);
    if (colon != NULL) column = atoi(colon + 1);
    if (line < 1) line = 1;
    if (line > total) line = total;
    if (column < 1) column = 1;
    {
        size_t start = code_buffer_line_start(&doc->buf, line - 1), end = code_buffer_line_end(&doc->buf, line - 1);
        size_t position = start;
        int c = 1;
        while (position < end && c < column) { position = code_buffer_utf8_next(&doc->buf, position); c++; }
        goto_position(position);
    }
    close_bar();
}

static void replace_current(void) {
    doc_t *doc = cur();
    size_t a, b, flen = strlen(g_find);
    if (flen == 0) return;
    sel_range(doc, &a, &b);
    if (b - a == flen && code_buffer_find(&doc->buf, g_find, flen, a, 1, g_opt_case, g_opt_word, 0) == (long)a) {
        begin_group(0);
        replace_range(a, flen, g_replace, strlen(g_replace), a + strlen(g_replace));
    }
    find_step(1, 1);
}

static void replace_all(void) {
    doc_t *doc = cur();
    size_t flen = strlen(g_find), rlen = strlen(g_replace), p = 0;
    size_t *positions = NULL;
    int count = 0, capacity = 0;
    if (flen == 0) return;
    for (;;) {
        long pos = code_buffer_find(&doc->buf, g_find, flen, p, 1, g_opt_case, g_opt_word, 0);
        if (pos < 0) break;
        if (count == capacity) {
            size_t *grown = (size_t *)realloc(positions, sizeof(size_t) * (size_t)(capacity ? capacity * 2 : 256));
            if (grown == NULL) break;
            positions = grown;
            capacity = capacity ? capacity * 2 : 256;
        }
        positions[count++] = (size_t)pos;
        p = (size_t)pos + flen;
    }
    if (count > 0) {
        begin_group(0);
        for (int i = count - 1; i >= 0; i--) replace_range(positions[i], flen, g_replace, rlen, positions[i] + rlen);
        {
            char message[96];
            snprintf(message, sizeof(message), "Replaced %d occurrences", count);
            snprintf(g_status, sizeof(g_status), "%s", message);
            g_status_tick = window_ticks();
        }
    } else set_status("No results");
    free(positions);
}

static int field_input(char *buffer, size_t capacity, int digits_only) {
    const char *typed = window_text_input_this_frame();
    size_t length = strlen(buffer);
    int changed = 0;
    if (typed != NULL) {
        for (size_t i = 0; typed[i] != '\0' && length + 2 < capacity; i++) {
            unsigned char c = (unsigned char)typed[i];
            if (c < 32 || c == 127) continue;
            if (digits_only && !isdigit(c) && c != ':') continue;
            buffer[length++] = (char)c;
            changed = 1;
        }
        buffer[length] = '\0';
    }
    if (window_key_just_pressed_backspace() && length > 0) {
        if (window_ctrl_held()) length = 0;
        else {
            length--;
            while (length > 0 && ((unsigned char)buffer[length] & 0xC0) == 0x80) length--;
        }
        buffer[length] = '\0';
        changed = 1;
    }
    if (window_key_just_pressed_paste()) {
        char *clip = window_get_clipboard_text();
        if (clip != NULL) {
            for (size_t i = 0; clip[i] != '\0' && clip[i] != '\n' && clip[i] != '\r' && length + 2 < capacity; i++) {
                unsigned char c = (unsigned char)clip[i];
                if (c < 32 || (digits_only && !isdigit(c) && c != ':')) continue;
                buffer[length++] = (char)c;
                changed = 1;
            }
            buffer[length] = '\0';
            free(clip);
        }
    }
    return changed;
}

static void field_keys(void) {
    int shift = window_shift_held();
    if (g_field == 1) {
        if (field_input(g_find, sizeof(g_find), 0)) {
            doc_t *doc = cur();
            if (g_find[0] != '\0') {
                size_t a, b;
                sel_range(doc, &a, &b);
                doc->cursor = doc->anchor = a;
                find_step(1, 1);
            }
        }
    } else if (g_field == 2) field_input(g_replace, sizeof(g_replace), 0);
    else if (g_field == 3) field_input(g_goto, sizeof(g_goto), 1);
    if (window_key_just_pressed_enter()) {
        if (g_field == 3) goto_apply();
        else if (g_field == 1) find_step(!shift, 0);
        else if (g_field == 2) replace_current();
    }
    if (window_key_just_pressed_tab() && g_bar_mode == 2) g_field = g_field == 1 ? 2 : 1;
    if (window_key_event(WINDOW_KEY_ESCAPE) || window_key_just_pressed_escape()) close_bar();
    if (window_key_event(WINDOW_KEY_F3)) find_step(!shift, 0);
    {
        int f = window_key_event(WINDOW_KEY_LETTER('f'));
        int h = window_key_event(WINDOW_KEY_LETTER('h'));
        int g = window_key_event(WINDOW_KEY_LETTER('g'));
        if ((f & WINDOW_MOD_CTRL) && g_bar_mode != 0) { g_bar_mode = 1; g_field = 1; }
        if ((h & WINDOW_MOD_CTRL)) open_bar(2);
        if ((g & WINDOW_MOD_CTRL)) open_bar(3);
    }
}

static int line_is_ascii(const char *p, size_t n) {
    for (size_t i = 0; i < n; i++) if ((unsigned char)p[i] >= 0x80) return 0;
    return 1;
}

static int text_px(const char *line, size_t count, int ascii) {
    char buffer[2300];
    size_t out = 0;
    int col = 0;
    if (count > 2000) count = 2000;
    for (size_t i = 0; i < count && out + 6 < sizeof(buffer); i++) {
        unsigned char c = (unsigned char)line[i];
        if (c == '\t') {
            int spaces = TAB_WIDTH - col % TAB_WIDTH;
            while (spaces-- > 0 && out + 2 < sizeof(buffer)) { buffer[out++] = ' '; col++; }
        } else {
            buffer[out++] = (char)c;
            if ((c & 0xC0) != 0x80) col++;
        }
    }
    if (ascii) return cols_px(col);
    buffer[out] = '\0';
    return font_measure_text(buffer, FONT_WEIGHT_MONO, g_font_px);
}

static int caret_px(doc_t *doc, size_t pos) {
    int line = code_buffer_line_of(&doc->buf, pos);
    size_t ls = code_buffer_line_start(&doc->buf, line), le = code_buffer_line_end(&doc->buf, line);
    if (pos > le) pos = le;
    return text_px(doc->buf.text + ls, pos - ls, line_is_ascii(doc->buf.text + ls, pos - ls));
}

static void set_zoom(int px) {
    doc_t *doc = cur();
    int before = g_font_px;
    apply_font(px);
    if (before != g_font_px && doc != NULL) { doc->scroll_y = doc->scroll_y / (before + 9) * g_line_h; g_follow_cursor = 1; }
}

typedef struct { int x, y, w, h; } rect_t;

typedef enum {
    B_NEW, B_OPEN, B_SAVE, B_SAVE_AS, B_UNDO, B_REDO, B_FIND, B_REPLACE, B_GOTO, B_ZOOM_OUT, B_ZOOM_IN, B_COUNT
} toolbar_button_t;

typedef struct { const char *tip; int icon; const char *label; int gap_before; } button_def_t;

static const button_def_t g_buttons[B_COUNT] = {
    { "New file (Ctrl+N)", ICON_file, NULL, 0 },
    { "Open file (Ctrl+O)", ICON_folder, NULL, 0 },
    { "Save (Ctrl+S)", ICON_save, NULL, 0 },
    { "Save as", ICON_save_as, NULL, 0 },
    { "Undo (Ctrl+Z)", ICON_undo, NULL, 1 },
    { "Redo (Ctrl+Y)", ICON_redo, NULL, 0 },
    { "Find (Ctrl+F)", ICON_search, NULL, 1 },
    { "Replace (Ctrl+H)", ICON_replace, NULL, 0 },
    { "Go to line (Ctrl+G)", ICON_goto_line, NULL, 0 },
    { "Smaller text (Ctrl+-)", -1, "A-", 1 },
    { "Larger text (Ctrl++)", -1, "A+", 0 }
};

typedef struct { const char *label; int action; } quick_key_t;

enum { Q_ESC, Q_TAB, Q_CTRL, Q_SHIFT, Q_LEFT, Q_UP, Q_DOWN, Q_RIGHT, Q_HOME, Q_END };

static const quick_key_t g_quick_keys[] = {
    { "Esc", Q_ESC }, { "Tab", Q_TAB }, { "Ctrl", Q_CTRL }, { "Shift", Q_SHIFT },
    { "", Q_LEFT }, { "", Q_UP }, { "", Q_DOWN }, { "", Q_RIGHT }, { "Home", Q_HOME }, { "End", Q_END }
};
#define QUICK_COUNT ((int)(sizeof(g_quick_keys) / sizeof(g_quick_keys[0])))
#define QUICK_GAP 6

static layout_t g_lay;
static int g_show_quick = 0;
static int g_prev_down = 0;
static int g_vdrag = 0;
static int g_num_for = 0, g_num_px = 11, g_num_w = 7;
static float g_btn_anim[B_COUNT];
static int g_hot_button = -1;
static unsigned g_hot_tick = 0;
static int g_quick_press = -1;
static int g_drag_axis = 0;
static float g_fling_vy = 0.0f;
static int g_selecting = 0, g_press_in_area = 0, g_press_x = 0, g_press_y = 0, g_moved = 0, g_long = 0;
static unsigned g_press_tick = 0, g_click_tick = 0;
static int g_click_x = 0, g_click_y = 0, g_clicks = 0;
static int g_pinching = 0, g_pinch_px = 0;
static float g_pinch_start = 1.0f;
static int g_gutter_anchor_line = 0;

static int in_rect(rect_t r, int x, int y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }

static void ensure_numbers_metrics(void) {
    if (g_num_for == g_font_px) return;
    g_num_for = g_font_px;
    g_num_px = g_font_px - 2 < 10 ? 10 : g_font_px - 2;
    g_num_w = font_measure_text("0000000000", FONT_WEIGHT_MONO, g_num_px) / 10;
    if (g_num_w < 5) g_num_w = g_num_px * 6 / 10;
}

#define TOOLBAR_START_OPEN 1
#if defined(__ANDROID__)
#undef TOOLBAR_START_OPEN
#define TOOLBAR_START_OPEN 0
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
#undef TOOLBAR_START_OPEN
#define TOOLBAR_START_OPEN 0
#endif
#endif

static int g_tool_open = TOOLBAR_START_OPEN;
static float g_tool_anim = (float)TOOLBAR_START_OPEN;
static float g_ctrl_anim[3];

static int toolbar_height(void) { return (int)(TOOLBAR_H * g_tool_anim + 0.5f); }

static int tab_ctrl_count(void) { return g_tool_open ? 1 : 3; }

static int tab_ctrl_total(void) { return TAB_CTRL_W * tab_ctrl_count() + 8; }

static rect_t tab_ctrl_rect(int index) {
    int tab_h = g_tabs_ready ? g_doc_tabs.style.height : 28;
    rect_t r;
    r.w = TAB_CTRL_W - 4;
    r.h = tab_h - 8;
    r.x = g_lay.x + g_lay.w - 6 - (index + 1) * TAB_CTRL_W + 2;
    r.y = g_lay.tab_y + 4;
    return r;
}

static void compute_layout(int x, int y, int w, int h) {
    doc_t *doc = cur();
    int lines = doc != NULL ? code_buffer_line_count(&doc->buf) : 1, digits = 1, tab_h = g_tabs_ready ? g_doc_tabs.style.height : 28;
    ensure_numbers_metrics();
    for (int n = lines; n >= 10; n /= 10) digits++;
    if (digits < 3) digits = 3;
    g_lay.x = x; g_lay.y = y; g_lay.w = w; g_lay.h = h;
    g_lay.tab_y = y + toolbar_height();
    g_lay.bar_y = g_lay.tab_y + tab_h;
    g_lay.bar_h = bar_height();
    g_lay.quick_y = g_lay.bar_y + g_lay.bar_h;
    g_lay.quick_h = g_show_quick ? QUICK_H : 0;
    g_lay.top = g_lay.quick_y + g_lay.quick_h;
    g_lay.status_y = y + h - STATUS_H;
    g_lay.bottom = g_lay.status_y;
    g_lay.gutter_w = 24 + digits * g_num_w;
    g_lay.text_x = x + g_lay.gutter_w + 10;
    g_view_w = w - g_lay.gutter_w - 10 - UI_SCROLLBAR_WIDTH;
    g_view_h = g_lay.bottom - g_lay.top;
    if (g_view_h < g_line_h) g_view_h = g_line_h;
}

static rect_t button_rect(int index) {
    int x = g_lay.x + 8;
    rect_t r;
    for (int i = 0; i <= index; i++) {
        if (g_buttons[i].gap_before) x += 10;
        if (i == index) break;
        x += 30 + 3;
    }
    r.x = x; r.y = g_lay.y + (TOOLBAR_H - 28) / 2; r.w = 30; r.h = 28;
    return r;
}

typedef enum {
    R_FIND_FIELD, R_COUNT_LABEL, R_CASE, R_WORD, R_PREV, R_NEXT, R_CLOSE, R_REPL_FIELD, R_REPL_ONE, R_REPL_ALL,
    R_GOTO_FIELD, R_GOTO_BTN, R_RECT_COUNT
} bar_rect_t;

static void bar_layout(rect_t out[R_RECT_COUNT]) {
    int x = g_lay.x + 10, right = g_lay.x + g_lay.w - 10, y = g_lay.bar_y + 4, h = BAR_ROW_H - 8;
    memset(out, 0, sizeof(rect_t) * R_RECT_COUNT);
    out[R_CLOSE] = (rect_t){ right - 26, y + 1, 26, h - 2 };
    if (g_bar_mode == 3) {
        int field_w = g_lay.w > 520 ? 240 : g_lay.w - 150;
        out[R_GOTO_FIELD] = (rect_t){ x + 90, y, field_w, h };
        out[R_GOTO_BTN] = (rect_t){ x + 90 + field_w + 8, y, 54, h };
        return;
    }
    {
        int controls = 74 + 32 + 32 + 28 + 30 + 26;
        int fw = g_lay.w - 20 - controls - 8;
        int cx;
        if (fw > 420) fw = 420;
        if (fw < 60) fw = 60;
        out[R_FIND_FIELD] = (rect_t){ x, y, fw, h };
        cx = x + fw + 8;
        out[R_COUNT_LABEL] = (rect_t){ cx, y, 70, h };
        out[R_CASE] = (rect_t){ cx + 74, y + 1, 28, h - 2 };
        out[R_WORD] = (rect_t){ cx + 74 + 32, y + 1, 28, h - 2 };
        out[R_PREV] = (rect_t){ cx + 74 + 64, y + 1, 26, h - 2 };
        out[R_NEXT] = (rect_t){ cx + 74 + 64 + 28, y + 1, 26, h - 2 };
        out[R_CLOSE] = (rect_t){ cx + 74 + 64 + 28 + 30, y + 1, 26, h - 2 };
        if (out[R_CLOSE].x + out[R_CLOSE].w > right) out[R_CLOSE].x = right - 26;
    }
    if (g_bar_mode == 2) {
        int y2 = y + BAR_ROW_H;
        int fw = out[R_FIND_FIELD].w;
        out[R_REPL_FIELD] = (rect_t){ x, y2, fw, h };
        out[R_REPL_ONE] = (rect_t){ x + fw + 8, y2, 72, h };
        out[R_REPL_ALL] = (rect_t){ x + fw + 8 + 72 + 6, y2, 72, h };
    }
}

static int is_ascii_line(doc_t *doc, int line) {
    size_t s = code_buffer_line_start(&doc->buf, line), e = code_buffer_line_end(&doc->buf, line);
    return line_is_ascii(doc->buf.text + s, e - s);
}

static size_t position_from_point(doc_t *doc, int px, int py) {
    int total = code_buffer_line_count(&doc->buf);
    int line = (py - g_lay.top + doc->scroll_y) / g_line_h;
    int target = px - g_lay.text_x + doc->scroll_x;
    size_t ls, le, p;
    if (py - g_lay.top + doc->scroll_y < 0) line = 0;
    if (line < 0) line = 0;
    if (line >= total) line = total - 1;
    ls = code_buffer_line_start(&doc->buf, line);
    le = code_buffer_line_end(&doc->buf, line);
    if (target <= 0) return ls;
    if (is_ascii_line(doc, line)) {
        int col = (target * 32 + g_char_w32 / 2) / (g_char_w32 > 0 ? g_char_w32 : 1);
        return position_for_column(doc, line, col);
    }
    p = ls;
    {
        int ascii = 0, previous = 0;
        while (p < le) {
            size_t next = code_buffer_utf8_next(&doc->buf, p);
            int width = text_px(doc->buf.text + ls, next - ls, ascii);
            if (target < (previous + width) / 2) break;
            previous = width;
            p = next;
        }
    }
    return p;
}

static void select_word_at(size_t position) {
    doc_t *doc = cur();
    size_t a = position, b = position;
    const char *t = doc->buf.text;
    while (a > 0 && is_word_char(t[a - 1])) a--;
    while (b < doc->buf.length && is_word_char(t[b])) b++;
    if (a == b && b < doc->buf.length) b = code_buffer_utf8_next(&doc->buf, b);
    doc->anchor = a;
    doc->cursor = b;
    g_follow_cursor = 0;
}

static void focus_editor(void) {
    g_has_focus = 1;
    g_field = 0;
    window_start_text_input();
}

static void follow_cursor(doc_t *doc) {
    int line = cursor_line(doc), top = line * g_line_h, caret;
    int margin = g_line_h;
    if (top < doc->scroll_y) doc->scroll_y = top;
    if (top + g_line_h > doc->scroll_y + g_view_h) doc->scroll_y = top + g_line_h - g_view_h;
    if (g_cand_count > 0 && top + g_line_h + POPUP_ROWS * POPUP_ROW_H > doc->scroll_y + g_view_h && g_view_h > POPUP_ROWS * POPUP_ROW_H + 2 * g_line_h)
        doc->scroll_y = top + g_line_h + POPUP_ROWS * POPUP_ROW_H + 6 - g_view_h;
    (void)margin;
    caret = caret_px(doc, doc->cursor);
    if (caret < doc->scroll_x + 30) doc->scroll_x = caret - 30;
    if (caret > doc->scroll_x + g_view_w - 40) doc->scroll_x = caret - g_view_w + 40;
    if (doc->scroll_x < 0) doc->scroll_x = 0;
    if (doc->scroll_y < 0) doc->scroll_y = 0;
}

static void do_zoom(int delta) { set_zoom(g_font_px + delta); }

static void run_toolbar_action(int index) {
    switch (index) {
        case B_NEW: new_doc(); break;
        case B_OPEN: open_file_dialog(); break;
        case B_SAVE: save_active(0); break;
        case B_SAVE_AS: save_active(1); break;
        case B_UNDO: if (cur() != NULL) { do_undo(); completion_close(); } break;
        case B_REDO: if (cur() != NULL) { do_redo(); completion_close(); } break;
        case B_FIND: if (g_bar_mode == 1) close_bar(); else open_bar(1); break;
        case B_REPLACE: if (g_bar_mode == 2) close_bar(); else open_bar(2); break;
        case B_GOTO: if (g_bar_mode == 3) close_bar(); else open_bar(3); break;
        case B_ZOOM_OUT: do_zoom(-1); break;
        case B_ZOOM_IN: do_zoom(1); break;
        default: break;
    }
}

static void quick_rect(int index, rect_t *r) {
    int usable = g_lay.w - 16 - QUICK_GAP * (QUICK_COUNT - 1);
    int kw = usable / QUICK_COUNT, total;
    if (kw > 78) kw = 78;
    if (kw < 30) kw = 30;
    total = kw * QUICK_COUNT + QUICK_GAP * (QUICK_COUNT - 1);
    r->x = g_lay.x + (g_lay.w - total) / 2 + index * (kw + QUICK_GAP);
    r->y = g_lay.quick_y + 4;
    r->w = kw;
    r->h = g_lay.quick_h - 9;
}

static void quick_home(doc_t *doc, int ctrl, int extend) {
    if (ctrl) move_cursor_to(0, extend);
    else {
        int line = cursor_line(doc);
        size_t start = code_buffer_line_start(&doc->buf, line), first = line_indent_end(doc, line);
        move_cursor_to(doc->cursor != first ? first : start, extend);
    }
}

static void run_quick_key(int index) {
    doc_t *doc = cur();
    int action = g_quick_keys[index].action;
    int mods = window_get_virtual_mods();
    int ctrl = (mods & WINDOW_MOD_CTRL) != 0, shift = (mods & WINDOW_MOD_SHIFT) != 0;
    if (doc == NULL) return;
    g_field = 0;
    if (action == Q_CTRL) { window_set_virtual_mods(mods ^ WINDOW_MOD_CTRL); return; }
    if (action == Q_SHIFT) { window_set_virtual_mods(mods ^ WINDOW_MOD_SHIFT); return; }
    switch (action) {
        case Q_ESC:
            completion_close();
            if (g_bar_mode != 0) close_bar();
            else if (has_selection(doc)) doc->anchor = doc->cursor;
            break;
        case Q_TAB: {
            int n = TAB_WIDTH - visual_column(doc, doc->cursor) % TAB_WIDTH;
            char spaces[8] = "        ";
            if (selection_spans_lines(doc)) transform_lines(shift);
            else { begin_group(0); insert_text(spaces, (size_t)n); }
            completion_close();
            break;
        }
        case Q_LEFT:
            if (has_selection(doc) && !shift) move_cursor_to(doc->anchor < doc->cursor ? doc->anchor : doc->cursor, 0);
            else move_cursor_to(ctrl ? word_step(doc, doc->cursor, -1) : code_buffer_utf8_prev(&doc->buf, doc->cursor), shift);
            completion_close();
            break;
        case Q_RIGHT:
            if (has_selection(doc) && !shift) move_cursor_to(doc->anchor > doc->cursor ? doc->anchor : doc->cursor, 0);
            else move_cursor_to(ctrl ? word_step(doc, doc->cursor, 1) : code_buffer_utf8_next(&doc->buf, doc->cursor), shift);
            completion_close();
            break;
        case Q_UP: move_vertical(-1, shift); completion_close(); break;
        case Q_DOWN: move_vertical(1, shift); completion_close(); break;
        case Q_HOME: quick_home(doc, ctrl, shift); completion_close(); break;
        case Q_END:
            if (ctrl) move_cursor_to(doc->buf.length, shift);
            else move_cursor_to(code_buffer_line_end(&doc->buf, cursor_line(doc)), shift);
            completion_close();
            break;
        default: break;
    }
    window_set_virtual_mods(0);
}

static void edit_input(void) {
    doc_t *doc = cur();
    int ctrl = window_ctrl_held(), shift = window_shift_held(), alt = window_alt_held();
    unsigned before_revision = doc->buf.revision;
    size_t before_cursor = doc->cursor;
    int typing = 0, force = 0, popup = g_cand_count > 0, handled_enter = 0, handled_tab = 0;
    int up = window_key_just_pressed_up(), down = window_key_just_pressed_down();
    int enter = window_key_just_pressed_enter(), tab = window_key_just_pressed_tab();
    const char *typed = window_text_input_this_frame();
    int key_d = window_key_event(WINDOW_KEY_LETTER('d')), key_k = window_key_event(WINDOW_KEY_LETTER('k'));
    int key_l = window_key_event(WINDOW_KEY_LETTER('l')), key_space = window_key_event(WINDOW_KEY_SPACE);
    int key_page_up = window_key_event(WINDOW_KEY_PAGE_UP), key_page_down = window_key_event(WINDOW_KEY_PAGE_DOWN);
    int escape = window_key_event(WINDOW_KEY_ESCAPE) || window_key_just_pressed_escape();

    if (popup) {
        if (up) { g_cand_sel = (g_cand_sel + g_cand_count - 1) % g_cand_count; up = 0; }
        else if (down) { g_cand_sel = (g_cand_sel + 1) % g_cand_count; down = 0; }
        if (g_cand_sel < g_cand_scroll) g_cand_scroll = g_cand_sel;
        if (g_cand_sel >= g_cand_scroll + POPUP_ROWS) g_cand_scroll = g_cand_sel - POPUP_ROWS + 1;
        if (g_cand_sel == 0 && g_cand_scroll > 0 && g_cand_sel < g_cand_scroll) g_cand_scroll = 0;
        if (enter || tab) {
            completion_accept(g_cand_sel);
            handled_enter = enter;
            handled_tab = tab;
            enter = tab = 0;
        }
        if (escape) { completion_close(); escape = 0; }
    }

    if (typed != NULL && typed[0] != '\0' && !(ctrl && !alt)) {
        for (size_t i = 0; typed[i] != '\0';) {
            char piece[8];
            size_t n = 1;
            unsigned char c = (unsigned char)typed[i];
            if (c >= 0xF0) n = 4; else if (c >= 0xE0) n = 3; else if (c >= 0xC0) n = 2;
            for (size_t k = 0; k < n && typed[i + k] != '\0'; k++) piece[k] = typed[i + k];
            piece[n] = '\0';
            if (c >= 32 && c != 127) { begin_group(1); type_text(piece); typing = 1; }
            i += n;
        }
    }

    if (enter && !handled_enter) {
        begin_group(0);
        if (ctrl) smart_enter(shift, !shift);
        else smart_enter(0, 0);
    }
    if (tab && !handled_tab && !ctrl) {
        if (shift || selection_spans_lines(doc)) transform_lines(shift ? 1 : 0);
        else {
            char spaces[8] = "        ";
            begin_group(0);
            insert_text(spaces, (size_t)(TAB_WIDTH - visual_column(doc, doc->cursor) % TAB_WIDTH));
        }
    }
    if (window_key_just_pressed_backspace()) { begin_group(2); smart_backspace(ctrl); typing = 1; }
    if (window_key_just_pressed_delete()) { begin_group(3); delete_forward(ctrl); typing = 1; }

    if (window_key_just_pressed_left()) {
        size_t a, b;
        sel_range(doc, &a, &b);
        if (has_selection(doc) && !shift && !ctrl) move_cursor_to(a, 0);
        else move_cursor_to(ctrl ? word_step(doc, doc->cursor, -1) : code_buffer_utf8_prev(&doc->buf, doc->cursor), shift);
    }
    if (window_key_just_pressed_right()) {
        size_t a, b;
        sel_range(doc, &a, &b);
        if (has_selection(doc) && !shift && !ctrl) move_cursor_to(b, 0);
        else move_cursor_to(ctrl ? word_step(doc, doc->cursor, 1) : code_buffer_utf8_next(&doc->buf, doc->cursor), shift);
    }
    if (up) { if (alt) move_lines(-1); else move_vertical(-1, shift); }
    if (down) { if (alt) move_lines(1); else move_vertical(1, shift); }
    if (key_page_up) move_vertical(-(g_view_h / g_line_h > 2 ? g_view_h / g_line_h - 1 : 1), shift);
    if (key_page_down) move_vertical(g_view_h / g_line_h > 2 ? g_view_h / g_line_h - 1 : 1, shift);
    if (window_key_just_pressed_home()) {
        if (ctrl) move_cursor_to(0, shift);
        else {
            int line = cursor_line(doc);
            size_t start = code_buffer_line_start(&doc->buf, line), first = line_indent_end(doc, line);
            move_cursor_to(doc->cursor != first ? first : start, shift);
        }
    }
    if (window_key_just_pressed_end()) {
        if (ctrl) move_cursor_to(doc->buf.length, shift);
        else move_cursor_to(code_buffer_line_end(&doc->buf, cursor_line(doc)), shift);
    }

    if (window_key_just_pressed_select_all()) { doc->anchor = 0; doc->cursor = doc->buf.length; g_last_kind = 0; }
    if (window_key_just_pressed_copy()) copy_selection(0);
    if (window_key_just_pressed_cut()) { copy_selection(1); typing = 0; }
    if (window_key_just_pressed_paste()) paste_clipboard();
    if (window_key_just_pressed_undo()) { do_undo(); completion_close(); }
    if (window_key_just_pressed_redo()) { do_redo(); completion_close(); }
    if (window_key_just_pressed_comment()) transform_lines(2);
    if ((key_d & WINDOW_MOD_CTRL)) duplicate_lines();
    if ((key_k & WINDOW_MOD_CTRL) && (key_k & WINDOW_MOD_SHIFT)) delete_lines();
    if ((key_l & WINDOW_MOD_CTRL)) select_line();
    if ((key_space & WINDOW_MOD_CTRL)) force = 1;
    if ((window_key_event(WINDOW_KEY_LETTER('f')) & WINDOW_MOD_CTRL)) open_bar(1);
    if ((window_key_event(WINDOW_KEY_LETTER('h')) & WINDOW_MOD_CTRL)) open_bar(2);
    if ((window_key_event(WINDOW_KEY_LETTER('g')) & WINDOW_MOD_CTRL)) open_bar(3);
    if (window_key_event(WINDOW_KEY_F3)) {
        if (g_find[0] == '\0') open_bar(1);
        else find_step(!shift, 0);
    }
    if (escape) {
        if (g_bar_mode != 0) close_bar();
        else if (has_selection(doc)) doc->anchor = doc->cursor;
    }

    if (force) completion_refresh(1);
    else if (doc->buf.revision != before_revision) {
        if (typing) completion_refresh(0);
        else completion_close();
    } else if (doc->cursor != before_cursor) completion_close();
}

static void handle_pinch(void) {
    int x1, y1, x2, y2;
    if (window_touch_count() >= 2 && window_touch_point(0, &x1, &y1) && window_touch_point(1, &x2, &y2)) {
        float dx = (float)(x1 - x2), dy = (float)(y1 - y2);
        float distance = dx * dx + dy * dy;
        int i = 0;
        float root = distance;
        if (root > 0.0f) { root = distance / 2.0f + 1.0f; for (i = 0; i < 12; i++) root = 0.5f * (root + distance / root); }
        if (!g_pinching) { g_pinching = 1; g_press_in_area = 0; g_selecting = 0; g_fling_vy = 0.0f; g_pinch_start = root < 1.0f ? 1.0f : root; g_pinch_px = g_font_px; }
        else {
            int px = (int)((float)g_pinch_px * root / g_pinch_start + 0.5f);
            if (px != g_font_px) set_zoom(px);
        }
    } else g_pinching = 0;
}

static void update_mouse_in_code(doc_t *doc, int press, int down, int released) {
    int mx = window_mouse_x(), my = window_mouse_y();
    int touch = window_pointer_is_touch();
    rect_t area = { g_lay.x, g_lay.top, g_lay.w - UI_SCROLLBAR_WIDTH, g_view_h };
    int inside = in_rect(area, mx, my);
    if (!g_has_focus || g_field != 0 || !g_selecting) { /* cursor shape */ }
    if (inside && !touch && g_bar_mode >= 0) window_set_cursor(mx >= g_lay.x + g_lay.gutter_w ? 3 : 0);
    if (press && inside && !g_vdrag) {
        g_press_in_area = 1;
        g_press_x = mx; g_press_y = my; g_moved = 0; g_long = 0; g_press_tick = window_ticks();
        g_drag_axis = 0; g_fling_vy = 0.0f;
        if (!touch) {
            unsigned now = window_ticks();
            if (mx < g_lay.x + g_lay.gutter_w) {
                int line = (my - g_lay.top + doc->scroll_y) / g_line_h, total = code_buffer_line_count(&doc->buf);
                if (line < 0) line = 0;
                if (line >= total) line = total - 1;
                g_gutter_anchor_line = line;
                doc->anchor = code_buffer_line_start(&doc->buf, line);
                doc->cursor = line + 1 < total ? code_buffer_line_start(&doc->buf, line + 1) : doc->buf.length;
                g_selecting = 2;
            } else {
                size_t pos = position_from_point(doc, mx, my);
                if (now - g_click_tick < 400u && abs(mx - g_click_x) < 6 && abs(my - g_click_y) < 6) g_clicks++; else g_clicks = 1;
                g_click_tick = now; g_click_x = mx; g_click_y = my;
                if (g_clicks == 2) { select_word_at(pos); g_selecting = 0; }
                else if (g_clicks >= 3) {
                    int line = code_buffer_line_of(&doc->buf, pos), total = code_buffer_line_count(&doc->buf);
                    doc->anchor = code_buffer_line_start(&doc->buf, line);
                    doc->cursor = line + 1 < total ? code_buffer_line_start(&doc->buf, line + 1) : doc->buf.length;
                    g_selecting = 0;
                    g_clicks = 0;
                } else {
                    doc->cursor = pos;
                    if (!window_shift_held()) doc->anchor = pos;
                    g_selecting = 1;
                }
                doc->preferred_col = -1;
            }
            focus_editor();
            completion_close();
            g_last_kind = 0;
            g_follow_cursor = 0;
        }
    }
    if (g_press_in_area && down) {
        if (touch) {
            if (!g_moved && !g_long && (abs(mx - g_press_x) > 10 || abs(my - g_press_y) > 10)) {
                g_moved = 1;
                g_drag_axis = abs(mx - g_press_x) > abs(my - g_press_y) * 3 / 2 ? 2 : 1;
            }
            if (!g_moved && !g_long && window_ticks() - g_press_tick > 450u) {
                select_word_at(position_from_point(doc, mx, my));
                g_long = 1;
                focus_editor();
            } else if (g_long) {
                doc->cursor = position_from_point(doc, mx, my);
            } else if (g_moved) {
                float dt = window_get_delta_time();
                if (g_drag_axis == 1) {
                    int dy = window_mouse_delta_y();
                    doc->scroll_y -= dy;
                    if (dt > 0.0f) g_fling_vy = g_fling_vy * 0.6f + ((float)(-dy) / dt) * 0.4f;
                } else {
                    doc->scroll_x -= window_mouse_delta_x();
                    if (doc->scroll_x < 0) doc->scroll_x = 0;
                }
                g_follow_cursor = 0;
            }
        } else if (g_selecting == 1) {
            doc->cursor = position_from_point(doc, mx, my);
            g_follow_cursor = 1;
        } else if (g_selecting == 2) {
            int line = (my - g_lay.top + doc->scroll_y) / g_line_h, total = code_buffer_line_count(&doc->buf);
            if (line < 0) line = 0;
            if (line >= total) line = total - 1;
            if (line >= g_gutter_anchor_line) {
                doc->anchor = code_buffer_line_start(&doc->buf, g_gutter_anchor_line);
                doc->cursor = line + 1 < total ? code_buffer_line_start(&doc->buf, line + 1) : doc->buf.length;
            } else {
                doc->anchor = code_buffer_line_start(&doc->buf, g_gutter_anchor_line + 1 < total ? g_gutter_anchor_line + 1 : g_gutter_anchor_line);
                doc->cursor = code_buffer_line_start(&doc->buf, line);
            }
            g_follow_cursor = 1;
        }
    }
    if (released) {
        if (touch && g_press_in_area && !g_moved && !g_long && !ui_scrollbar_touch_active(&g_vdrag)) {
            doc->cursor = doc->anchor = position_from_point(doc, g_press_x, g_press_y);
            doc->preferred_col = -1;
            focus_editor();
            completion_close();
            g_last_kind = 0;
        }
        if (!(touch && g_moved && g_drag_axis == 1) || g_long) g_fling_vy = 0.0f;
        g_press_in_area = 0;
        g_selecting = 0;
    }
}

static int popup_geometry(int *px, int *py, int *pw, int *ph, int *rows);

static int update_popup_mouse(doc_t *doc, int press) {
    int x, y, w, h, rows, mx = window_mouse_x(), my = window_mouse_y();
    (void)doc;
    if (g_cand_count == 0 || !popup_geometry(&x, &y, &w, &h, &rows)) return 0;
    if (mx < x || mx >= x + w || my < y || my >= y + h) return 0;
    {
        int row = (my - y - 3) / POPUP_ROW_H;
        if (row >= 0 && row < rows) {
            int index = g_cand_scroll + row;
            if (index < g_cand_count) {
                if (press || window_mouse_delta_x() != 0 || window_mouse_delta_y() != 0) g_cand_sel = index;
                if (press) completion_accept(index);
            }
        }
        {
            int wheel = window_mouse_wheel_delta();
            if (wheel) {
                g_cand_scroll -= wheel;
                if (g_cand_scroll < 0) g_cand_scroll = 0;
                if (g_cand_scroll > g_cand_count - rows) g_cand_scroll = g_cand_count > rows ? g_cand_count - rows : 0;
            }
        }
    }
    return press;
}

static void update_bar(int press) {
    rect_t r[R_RECT_COUNT];
    int mx = window_mouse_x(), my = window_mouse_y();
    if (g_bar_mode == 0) return;
    bar_layout(r);
    if (in_rect(r[R_FIND_FIELD], mx, my) || in_rect(r[R_REPL_FIELD], mx, my) || in_rect(r[R_GOTO_FIELD], mx, my)) window_set_cursor(3);
    if (!press) return;
    if (in_rect(r[R_CLOSE], mx, my)) close_bar();
    else if (g_bar_mode == 3) {
        if (in_rect(r[R_GOTO_FIELD], mx, my)) g_field = 3;
        else if (in_rect(r[R_GOTO_BTN], mx, my)) goto_apply();
    } else {
        if (in_rect(r[R_FIND_FIELD], mx, my)) g_field = 1;
        else if (g_bar_mode == 2 && in_rect(r[R_REPL_FIELD], mx, my)) g_field = 2;
        else if (in_rect(r[R_CASE], mx, my)) { g_opt_case = !g_opt_case; g_match_revision = 0xFFFFFFFFu; }
        else if (in_rect(r[R_WORD], mx, my)) { g_opt_word = !g_opt_word; g_match_revision = 0xFFFFFFFFu; }
        else if (in_rect(r[R_PREV], mx, my)) find_step(0, 0);
        else if (in_rect(r[R_NEXT], mx, my)) find_step(1, 0);
        else if (g_bar_mode == 2 && in_rect(r[R_REPL_ONE], mx, my)) replace_current();
        else if (g_bar_mode == 2 && in_rect(r[R_REPL_ALL], mx, my)) replace_all();
    }
    window_start_text_input();
    g_has_focus = 1;
}

static void update_quick(int press, int down, int released) {
    int mx = window_mouse_x(), my = window_mouse_y();
    rect_t area = { g_lay.x, g_lay.quick_y, g_lay.w, g_lay.quick_h };
    (void)down;
    if (!g_show_quick) { g_quick_press = -1; return; }
    if (press && in_rect(area, mx, my)) {
        g_quick_press = -2;
        for (int i = 0; i < QUICK_COUNT; i++) {
            rect_t r;
            quick_rect(i, &r);
            if (in_rect(r, mx, my)) g_quick_press = i;
        }
    }
    if (released && g_quick_press != -1) {
        if (g_quick_press >= 0) {
            rect_t r;
            quick_rect(g_quick_press, &r);
            if (in_rect(r, mx, my)) run_quick_key(g_quick_press);
        }
        g_quick_press = -1;
    }
}

static void update_toolbar(int press) {
    int mx = window_mouse_x(), my = window_mouse_y(), hot = -1;
    if (g_tool_anim < 0.95f) {
        for (int i = 0; i < B_COUNT; i++) g_btn_anim[i] = 0.0f;
        g_hot_button = -1;
        return;
    }
    float dt = window_get_delta_time();
    (void)dt;
    for (int i = 0; i < B_COUNT; i++) {
        rect_t r = button_rect(i);
        int over = in_rect(r, mx, my) && !(window_mouse_left_down() && !press && g_press_in_area);
        g_btn_anim[i] = ui_kit_approach(g_btn_anim[i], over ? 1.0f : 0.0f, 9.0f);
        if (over) hot = i;
    }
    if (hot != g_hot_button) { g_hot_button = hot; g_hot_tick = window_ticks(); }
    if (hot >= 0) window_set_cursor(4);
    if (press && hot >= 0) run_toolbar_action(hot);
}

static void global_shortcuts(void) {
    int ctrl_n = window_key_event(WINDOW_KEY_LETTER('n')) & WINDOW_MOD_CTRL;
    int ctrl_o = window_key_event(WINDOW_KEY_LETTER('o')) & WINDOW_MOD_CTRL;
    int ctrl_w = window_key_event(WINDOW_KEY_LETTER('w')) & WINDOW_MOD_CTRL;
    int tab_ev = window_key_event(WINDOW_KEY_TAB);
    int plus = window_key_event(WINDOW_KEY_EQUALS), minus = window_key_event(WINDOW_KEY_MINUS), zero = window_key_event(WINDOW_KEY_ZERO);
    if (window_key_just_pressed_save()) save_active(0);
    if (ctrl_n) new_doc();
    if (ctrl_o) open_file_dialog();
    if (ctrl_w) close_doc(g_doc_active);
    if ((tab_ev & WINDOW_MOD_CTRL) && g_doc_count > 1) {
        int next = (tab_ev & WINDOW_MOD_SHIFT) ? (g_doc_active + g_doc_count - 1) % g_doc_count : (g_doc_active + 1) % g_doc_count;
        switch_doc(next);
    }
    if ((plus & WINDOW_MOD_CTRL)) do_zoom(1);
    if ((minus & WINDOW_MOD_CTRL)) do_zoom(-1);
    if ((zero & WINDOW_MOD_CTRL)) set_zoom(FONT_DEFAULT);
}

static void fill(int x, int y, int w, int h, ui_color_t c) { if (w > 0 && h > 0) window_fill_rect(x, y, w, h, UI_RGB(c)); }
static void fill_a(int x, int y, int w, int h, ui_color_t c, int a) { if (w > 0 && h > 0) window_fill_rect_alpha(x, y, w, h, c.r, c.g, c.b, (unsigned char)a); }
static void text_at(const char *s, int size, int x, int y, ui_color_t c) { ui_kit_text(s, size, x, y, UI_RGB(c)); }
static int text_center_y(int y, int h, int size) { return y + (h - ui_kit_text_height("Ag", size)) / 2; }

static unsigned line_hash(doc_t *doc, int line, int state, const code_symbols_t *headers) {
    size_t s = code_buffer_line_start(&doc->buf, line), e = code_buffer_line_end(&doc->buf, line);
    unsigned h = 2166136261u;
    h = hash_bytes(h, doc->buf.text + s, e - s);
    h = (h ^ (unsigned)state) * 16777619u;
    h = (h ^ (unsigned)g_font_px) * 16777619u;
    h = (h ^ (unsigned)ui_theme_is_light()) * 16777619u;
    h = (h ^ (unsigned)doc->symbols.count) * 16777619u;
    h = (h ^ (unsigned)(headers != NULL ? headers->count : 0)) * 16777619u;
    return h | 1u;
}

static void render_slot(doc_t *doc, int line, int state, const code_symbols_t *headers, line_slot_t *slot) {
    size_t s = code_buffer_line_start(&doc->buf, line), e = code_buffer_line_end(&doc->buf, line);
    size_t len = e - s;
    static unsigned char src_rgb[MAX_RENDER_BYTES * 3 + 8];
    static unsigned char dst_rgb[(MAX_RENDER_BYTES * 4 + 8) * 3];
    static char display[MAX_RENDER_BYTES * 4 + 8];
    size_t out = 0;
    int col = 0;
    font_text_image_t img;
    if (slot->tex != NULL) { window_destroy_texture(slot->tex); slot->tex = NULL; }
    slot->w = slot->h = 0;
    if (len == 0) return;
    if (len > MAX_RENDER_BYTES) {
        len = MAX_RENDER_BYTES;
        while (len > 0 && ((unsigned char)doc->buf.text[s + len] & 0xC0) == 0x80) len--;
    }
    code_syntax_colorize(doc->buf.text + s, (int)len, src_rgb, state, &doc->symbols, headers);
    for (size_t i = 0; i < len && out + 6 < sizeof(display); i++) {
        unsigned char c = (unsigned char)doc->buf.text[s + i];
        if (c == '\t') {
            int spaces = TAB_WIDTH - col % TAB_WIDTH;
            while (spaces-- > 0 && out + 6 < sizeof(display)) {
                display[out] = ' ';
                dst_rgb[out * 3] = dst_rgb[out * 3 + 1] = dst_rgb[out * 3 + 2] = 0x44;
                out++; col++;
            }
        } else {
            if (c < 32) c = ' ';
            display[out] = (char)c;
            dst_rgb[out * 3] = src_rgb[i * 3];
            dst_rgb[out * 3 + 1] = src_rgb[i * 3 + 1];
            dst_rgb[out * 3 + 2] = src_rgb[i * 3 + 2];
            out++;
            if ((c & 0xC0) != 0x80) col++;
        }
    }
    display[out] = '\0';
    img = font_render_text_colored(display, FONT_WEIGHT_MONO, g_font_px, dst_rgb);
    if (img.pixels != NULL) {
        slot->tex = window_create_texture(img.pixels, img.px_w, img.px_h);
        slot->w = img.width;
        slot->h = img.height;
        font_free_text_image(&img);
    }
}

static void draw_line_number(int number, int right, int y, int bright) {
    number_slot_t *slot = &g_numbers[number & 255];
    char text[16];
    if (slot->tex == NULL || slot->number != number) {
        if (slot->tex != NULL) window_destroy_texture(slot->tex);
        snprintf(text, sizeof(text), "%d", number);
        slot->tex = ui_make_text_texture(text, FONT_WEIGHT_MONO, g_num_px, &slot->w, &slot->h);
        slot->number = number;
    }
    if (slot->tex != NULL) {
        ui_color_t c = bright ? UI_COLOR_TEXT_PRIMARY : UI_COLOR_TEXT_DISABLED;
        window_draw_texture_tinted(slot->tex, right - slot->w, y + (g_line_h - slot->h) / 2, slot->w, slot->h, c.r, c.g, c.b);
    }
}

static int diag_for_line(doc_t *doc, int line) {
    int result = 0;
    const char *title = diagnostics_title();
    if (title == NULL || strcmp(title, doc->title) != 0) return 0;
    for (int i = 0; i < diagnostics_count(); i++) {
        const diagnostic_t *d = diagnostics_get(i);
        if (d != NULL && d->line == line + 1) {
            if (d->severity == DIAGNOSTIC_ERROR) return 2;
            result = 1;
        }
    }
    return result;
}

static void highlight_range(doc_t *doc, int line, size_t a, size_t b, int row_y, ui_color_t color, int alpha, int to_line_end_gap) {
    size_t ls = code_buffer_line_start(&doc->buf, line), le = code_buffer_line_end(&doc->buf, line);
    int x1, x2;
    if (b < ls || a > le) return;
    if (a < ls) a = ls;
    if (b > le) b = le;
    x1 = g_lay.text_x - doc->scroll_x + caret_px(doc, a);
    x2 = g_lay.text_x - doc->scroll_x + caret_px(doc, b);
    if (to_line_end_gap) x2 += cols_px(1) / 2 + 2;
    if (x2 <= x1) x2 = x1 + 2;
    fill_a(x1, row_y, x2 - x1, g_line_h, color, alpha);
}

static char g_word[64];

static void update_word_under_cursor(doc_t *doc) {
    const char *t = doc->buf.text;
    size_t a = doc->cursor, b = doc->cursor;
    g_word[0] = '\0';
    if (has_selection(doc)) return;
    while (a > 0 && is_word_char(t[a - 1])) a--;
    while (b < doc->buf.length && is_word_char(t[b])) b++;
    if (b - a < 2 || b - a >= sizeof(g_word) || isdigit((unsigned char)t[a])) return;
    memcpy(g_word, t + a, b - a);
    g_word[b - a] = '\0';
}

static void draw_code_area(doc_t *doc) {
    int total = code_buffer_line_count(&doc->buf);
    int first = doc->scroll_y / g_line_h, last = (doc->scroll_y + g_view_h) / g_line_h + 1;
    int cursor_ln = cursor_line(doc);
    size_t sel_a, sel_b;
    const code_symbols_t *headers = code_complete_headers();
    int area_w = g_lay.w - UI_SCROLLBAR_WIDTH;
    static size_t last_cursor = (size_t)-1;
    static int last_focus = 0;
    static const doc_t *last_doc = NULL;
    static unsigned caret_tick = 0;
    int blink_on;
    if (doc->cursor != last_cursor || g_has_focus != last_focus || doc != last_doc) {
        last_cursor = doc->cursor;
        last_focus = g_has_focus;
        last_doc = doc;
        caret_tick = window_ticks();
    }
    blink_on = ((window_ticks() / 530u) % 2u) == 0u || window_ticks() - doc->edit_tick < 450u || window_ticks() - caret_tick < 600u;
    if (first < 0) first = 0;
    if (last > total) last = total;
    sel_range(doc, &sel_a, &sel_b);
    ensure_states(doc);
    ensure_symbols(doc);
    slots_fit(total);
    if (g_slot_owner != doc) g_slot_owner = doc;
    update_word_under_cursor(doc);

    fill(g_lay.x, g_lay.top, area_w, g_view_h, UI_COLOR_SURFACE_BASE);
    fill(g_lay.x, g_lay.top, g_lay.gutter_w, g_view_h, UI_COLOR_SURFACE_PANEL);
    fill(g_lay.x + g_lay.gutter_w, g_lay.top, 1, g_view_h, UI_COLOR_SURFACE_BORDER);

    window_set_clip_rect(g_lay.x, g_lay.top, area_w, g_view_h);
    for (int line = first; line < last; line++) {
        int y = g_lay.top + line * g_line_h - doc->scroll_y;
        int is_cur = line == cursor_ln;
        int diag = diag_for_line(doc, line);
        if (is_cur && g_has_focus) fill_a(g_lay.x + g_lay.gutter_w + 1, y, area_w - g_lay.gutter_w - 1, g_line_h, UI_COLOR_TEXT_BRIGHT, 10);
        if (diag) fill_a(g_lay.x + g_lay.gutter_w + 1, y, area_w - g_lay.gutter_w - 1, g_line_h, diag == 2 ? UI_COLOR_DANGER : UI_COLOR_WARNING, 22);
        draw_line_number(line + 1, g_lay.x + g_lay.gutter_w - 12, y, is_cur);
        if (diag) {
            ui_color_t dc = diag == 2 ? UI_COLOR_DANGER : UI_COLOR_WARNING;
            fill(g_lay.x + 5, y + g_line_h / 2 - 3, 6, 6, dc);
        }
    }
    window_set_clip_rect(g_lay.x + g_lay.gutter_w + 1, g_lay.top, area_w - g_lay.gutter_w - 1, g_view_h);
    for (int line = first; line < last; line++) {
        int y = g_lay.top + line * g_line_h - doc->scroll_y;
        size_t ls = code_buffer_line_start(&doc->buf, line), le = code_buffer_line_end(&doc->buf, line);
        int text_x = g_lay.text_x - doc->scroll_x;
        int text_y;
        line_slot_t *slot;
        int state = doc->states[line];
        unsigned hash = line_hash(doc, line, state, headers);

        if (le + 1 > sel_a && ls <= sel_b && has_selection(doc)) {
            size_t a = sel_a > ls ? sel_a : ls, b = sel_b < le ? sel_b : le;
            int newline_selected = sel_b > le;
            int x1 = text_x + caret_px(doc, a), x2 = text_x + caret_px(doc, b);
            if (newline_selected) x2 += cols_px(1) / 2 + 3;
            if (x2 > x1) fill_a(x1, y, x2 - x1, g_line_h, UI_COLOR_SELECTION, 85);
        }
        if (g_bar_mode != 0 && g_find[0] != '\0' && line >= 0) {
            size_t flen = strlen(g_find);
            size_t p = ls;
            while (flen > 0 && p + flen <= le) {
                size_t found = (size_t)-1;
                for (size_t q = p; q + flen <= le; q++) {
                    size_t k = 0;
                    for (; k < flen; k++) {
                        char a = doc->buf.text[q + k], b = g_find[k];
                        if (!g_opt_case) { a = (char)tolower((unsigned char)a); b = (char)tolower((unsigned char)b); }
                        if (a != b) break;
                    }
                    if (k == flen) {
                        if (g_opt_word) {
                            int before = q > 0 && is_word_char(doc->buf.text[q - 1]);
                            int after = q + flen < doc->buf.length && is_word_char(doc->buf.text[q + flen]);
                            if (before || after) continue;
                        }
                        found = q;
                        break;
                    }
                }
                if (found == (size_t)-1) break;
                highlight_range(doc, line, found, found + flen, y, UI_COLOR_WARNING, 70, 0);
                p = found + flen;
            }
        } else if (g_word[0] != '\0') {
            size_t wlen = strlen(g_word);
            for (size_t q = ls; q + wlen <= le; q++) {
                if (memcmp(doc->buf.text + q, g_word, wlen) != 0) continue;
                if (q > ls && is_word_char(doc->buf.text[q - 1])) continue;
                if (q + wlen < doc->buf.length && is_word_char(doc->buf.text[q + wlen])) continue;
                highlight_range(doc, line, q, q + wlen, y, UI_COLOR_TEXT_BRIGHT, 26, 0);
                q += wlen - 1;
            }
        }
        if (g_matching_position >= 0 && (size_t)g_matching_position >= ls && (size_t)g_matching_position <= le) {
            highlight_range(doc, line, (size_t)g_matching_position, (size_t)g_matching_position + 1, y, UI_COLOR_ACCENT_BRIGHT, 80, 0);
        }
        if (g_matching_position >= 0 && doc->cursor > 0 && doc->cursor - 1 >= ls && doc->cursor - 1 < le + 1 && doc->cursor - 1 <= le) {
            if (g_matching_position >= 0) highlight_range(doc, line, doc->cursor - 1, doc->cursor, y, UI_COLOR_ACCENT_BRIGHT, 80, 0);
        }

        {
            int indent = (int)(line_indent_end(doc, line) - ls);
            int col = 0, guide = 0;
            for (int i = 0; i < indent; i++) {
                if (doc->buf.text[ls + (size_t)i] == '\t') col += TAB_WIDTH - col % TAB_WIDTH; else col++;
            }
            if (indent == 0 && le == ls) {
                int up = line - 1;
                while (up >= 0 && code_buffer_line_end(&doc->buf, up) == code_buffer_line_start(&doc->buf, up)) up--;
                if (up >= 0) {
                    size_t us = code_buffer_line_start(&doc->buf, up), ie = line_indent_end(doc, up);
                    for (size_t i = us; i < ie; i++) col += doc->buf.text[i] == '\t' ? TAB_WIDTH - col % TAB_WIDTH : 1;
                }
            }
            for (guide = TAB_WIDTH; guide < col + 1 && guide <= col; guide += TAB_WIDTH) {
                int gx = text_x + cols_px(guide - TAB_WIDTH) + 1;
                if (guide - TAB_WIDTH < col) fill_a(gx, y, 1, g_line_h, UI_COLOR_TEXT_BRIGHT, 16);
            }
        }

        slot = &g_slots[line];
        if (slot->hash != hash || (slot->tex == NULL && le > ls && slot->hash == 0)) {
            render_slot(doc, line, state, headers, slot);
            slot->hash = hash;
        }
        text_y = y + (g_line_h - (slot->h > 0 ? slot->h : g_font_px)) / 2;
        if (slot->tex != NULL) window_draw_texture(slot->tex, text_x, text_y, slot->w, slot->h);

        if (g_has_focus && g_field == 0 && blink_on && line == cursor_ln) {
            int cx = text_x + caret_px(doc, doc->cursor);
            fill(cx, y + 2, 2, g_line_h - 4, UI_COLOR_ACCENT_BRIGHT);
        }
    }
    window_clear_clip_rect();
}

static int popup_geometry(int *px, int *py, int *pw, int *ph, int *rows) {
    doc_t *doc = cur();
    int line, caret_x, width = 360, height, count = g_cand_count, below_y;
    if (doc == NULL || count <= 0) return 0;
    *rows = count < POPUP_ROWS ? count : POPUP_ROWS;
    height = *rows * POPUP_ROW_H + 6;
    line = cursor_line(doc);
    caret_x = g_lay.text_x - doc->scroll_x + caret_px(doc, g_cand_start < doc->cursor ? g_cand_start : doc->cursor);
    below_y = g_lay.top + (line + 1) * g_line_h - doc->scroll_y;
    if (width > g_lay.w - 20) width = g_lay.w - 20;
    if (caret_x + width > g_lay.x + g_lay.w - UI_SCROLLBAR_WIDTH - 4) caret_x = g_lay.x + g_lay.w - UI_SCROLLBAR_WIDTH - 4 - width;
    if (caret_x < g_lay.x + 4) caret_x = g_lay.x + 4;
    if (below_y + height > g_lay.bottom) below_y = g_lay.top + line * g_line_h - doc->scroll_y - height;
    if (below_y < g_lay.top) below_y = g_lay.top;
    *px = caret_x; *py = below_y; *pw = width; *ph = height;
    return 1;
}

static ui_color_t kind_color_light(int kind) {
    switch (kind) {
        case CODE_CANDIDATE_KEYWORD: return (ui_color_t){0xA0, 0x30, 0xB0, 0xFF};
        case CODE_CANDIDATE_FUNCTION: return (ui_color_t){0x1C, 0x6E, 0xC8, 0xFF};
        case CODE_CANDIDATE_TYPE: return (ui_color_t){0xA8, 0x74, 0x00, 0xFF};
        case CODE_CANDIDATE_MACRO: return (ui_color_t){0xB0, 0x5A, 0x10, 0xFF};
        case CODE_CANDIDATE_CONSTANT: return (ui_color_t){0x0E, 0x86, 0x96, 0xFF};
        case CODE_CANDIDATE_VARIABLE: return (ui_color_t){0x3E, 0x8A, 0x2A, 0xFF};
        case CODE_CANDIDATE_SNIPPET: return (ui_color_t){0x12, 0x8F, 0x82, 0xFF};
        case CODE_CANDIDATE_FILE: return (ui_color_t){0xC0, 0x40, 0x4C, 0xFF};
        default: return (ui_color_t){0x5A, 0x62, 0x70, 0xFF};
    }
}

static ui_color_t kind_color(int kind) {
    if (ui_theme_is_light()) return kind_color_light(kind);
    switch (kind) {
        case CODE_CANDIDATE_KEYWORD: return (ui_color_t){0xC5, 0x86, 0xC0, 0xFF};
        case CODE_CANDIDATE_FUNCTION: return (ui_color_t){0x61, 0xAF, 0xEF, 0xFF};
        case CODE_CANDIDATE_TYPE: return (ui_color_t){0xE5, 0xC0, 0x7B, 0xFF};
        case CODE_CANDIDATE_MACRO: return (ui_color_t){0xD1, 0x9A, 0x66, 0xFF};
        case CODE_CANDIDATE_CONSTANT: return (ui_color_t){0x56, 0xB6, 0xC2, 0xFF};
        case CODE_CANDIDATE_VARIABLE: return (ui_color_t){0x98, 0xC3, 0x79, 0xFF};
        case CODE_CANDIDATE_SNIPPET: return (ui_color_t){0x3D, 0xD6, 0xC6, 0xFF};
        case CODE_CANDIDATE_FILE: return (ui_color_t){0xE0, 0x6C, 0x75, 0xFF};
        default: return (ui_color_t){0x9C, 0xA3, 0xAF, 0xFF};
    }
}

static const char *kind_letter(int kind) {
    switch (kind) {
        case CODE_CANDIDATE_KEYWORD: return "k";
        case CODE_CANDIDATE_FUNCTION: return "f";
        case CODE_CANDIDATE_TYPE: return "T";
        case CODE_CANDIDATE_MACRO: return "#";
        case CODE_CANDIDATE_CONSTANT: return "c";
        case CODE_CANDIDATE_VARIABLE: return "v";
        case CODE_CANDIDATE_SNIPPET: return "s";
        case CODE_CANDIDATE_FILE: return "h";
        default: return "w";
    }
}

static void draw_popup(void) {
    int x, y, w, h, rows;
    static float appear = 0.0f;
    if (!popup_geometry(&x, &y, &w, &h, &rows)) { appear = 0.0f; return; }
    appear = ui_kit_approach(appear, 1.0f, 12.0f);
    fill_a(x + 2, y + 3, w, h, UI_COLOR_BACKDROP, 90);
    ui_kit_round_box(x, y, w, h, 6, UI_COLOR_SURFACE_RAISED.r, UI_COLOR_SURFACE_RAISED.g, UI_COLOR_SURFACE_RAISED.b,
                     UI_COLOR_SURFACE_BORDER.r, UI_COLOR_SURFACE_BORDER.g, UI_COLOR_SURFACE_BORDER.b);
    window_set_clip_rect(x, y + 2, w, h - 4);
    for (int i = 0; i < rows; i++) {
        int index = g_cand_scroll + i;
        int ry = y + 3 + i * POPUP_ROW_H;
        const code_candidate_t *c;
        ui_color_t kc;
        char detail[120];
        int label_w;
        if (index >= g_cand_count) break;
        c = &g_cand[index];
        kc = kind_color(c->kind);
        if (index == g_cand_sel) fill_a(x + 3, ry, w - 6, POPUP_ROW_H, UI_COLOR_BUTTON_BLUE, 150);
        fill_a(x + 8, ry + 4, 16, 16, kc, 55);
        text_at(kind_letter(c->kind), 11, x + 8 + (16 - ui_kit_text_width(kind_letter(c->kind), 11)) / 2, text_center_y(ry + 4, 16, 11), kc);
        text_at(c->label, 13, x + 32, text_center_y(ry, POPUP_ROW_H, 13), UI_COLOR_TEXT_BRIGHT);
        label_w = ui_kit_text_width(c->label, 13);
        if (c->detail[0] != '\0' && w - 40 - label_w > 60) {
            ui_kit_fit_text(c->detail, 11, w - 32 - label_w - 24, detail, sizeof(detail));
            text_at(detail, 11, x + 32 + label_w + 12, text_center_y(ry, POPUP_ROW_H, 11), UI_COLOR_TEXT_FAINT);
        }
    }
    window_clear_clip_rect();
    if (g_cand_count > rows) {
        int track = h - 8, thumb = track * rows / g_cand_count, pos = (track - thumb) * g_cand_scroll / (g_cand_count - rows);
        if (thumb < 12) thumb = 12;
        fill_a(x + w - 5, y + 4 + pos, 2, thumb, UI_COLOR_SCROLL_THUMB, 220);
    }
}

static void draw_signature(doc_t *doc) {
    int line, caret_x, w, h = 26, x, y, params_x;
    char before[200], current[100], after[200];
    const char *text = g_sig_text;
    const char *open, *close;
    int depth = 0, index = 0, start = -1, end = -1;
    if (!g_sig_valid || g_cand_count > 0 || g_sig_text[0] == '\0') return;
    open = strchr(text, '(');
    if (open == NULL) return;
    for (const char *p = open + 1; *p != '\0'; p++) {
        if (*p == '(') depth++;
        else if (*p == ')') { if (depth == 0) { end = (int)(p - text); if (start < 0 && index == g_sig_param) start = (int)(open + 1 - text); break; } depth--; }
        else if (*p == ',' && depth == 0) {
            if (index == g_sig_param) { end = (int)(p - text); break; }
            index++;
            if (index == g_sig_param) start = (int)(p + 1 - text);
        }
    }
    if (g_sig_param == 0 && start < 0) start = (int)(open + 1 - text);
    close = text + strlen(text);
    if (end < 0) end = (int)(close - text);
    if (start < 0 || start > end) { start = end = -1; }
    if (start >= 0) {
        while (text[start] == ' ') start++;
        snprintf(before, sizeof(before), "%.*s", start, text);
        snprintf(current, sizeof(current), "%.*s", end - start > 99 ? 99 : end - start, text + start);
        snprintf(after, sizeof(after), "%s", text + end);
    } else {
        snprintf(before, sizeof(before), "%s", text);
        current[0] = after[0] = '\0';
    }
    w = ui_kit_text_width(before, 12) + ui_kit_text_width(current, 12) + ui_kit_text_width(after, 12) + 20;
    if (w > g_lay.w - 20) w = g_lay.w - 20;
    line = cursor_line(doc);
    caret_x = g_lay.text_x - doc->scroll_x + caret_px(doc, doc->cursor);
    x = caret_x;
    if (x + w > g_lay.x + g_lay.w - UI_SCROLLBAR_WIDTH - 4) x = g_lay.x + g_lay.w - UI_SCROLLBAR_WIDTH - 4 - w;
    if (x < g_lay.x + 4) x = g_lay.x + 4;
    y = g_lay.top + line * g_line_h - doc->scroll_y - h - 2;
    if (y < g_lay.top) y = g_lay.top + (line + 1) * g_line_h - doc->scroll_y + 2;
    ui_kit_round_box(x, y, w, h, 6, UI_COLOR_SURFACE_RAISED.r, UI_COLOR_SURFACE_RAISED.g, UI_COLOR_SURFACE_RAISED.b,
                     UI_COLOR_SURFACE_BORDER.r, UI_COLOR_SURFACE_BORDER.g, UI_COLOR_SURFACE_BORDER.b);
    window_set_clip_rect(x + 2, y, w - 4, h);
    params_x = x + 10;
    text_at(before, 12, params_x, text_center_y(y, h, 12), UI_COLOR_TEXT_MUTED);
    params_x += ui_kit_text_width(before, 12);
    if (current[0] != '\0') {
        text_at(current, 12, params_x, text_center_y(y, h, 12), UI_COLOR_ACCENT_BRIGHT);
        fill(params_x, y + h - 7, ui_kit_text_width(current, 12), 1, UI_COLOR_ACCENT_BRIGHT);
        params_x += ui_kit_text_width(current, 12);
    }
    text_at(after, 12, params_x, text_center_y(y, h, 12), UI_COLOR_TEXT_MUTED);
    window_clear_clip_rect();
}

static void draw_toolbar(doc_t *doc) {
    if (g_tool_anim < 0.02f) return;
    window_set_clip_rect(g_lay.x, g_lay.y, g_lay.w, toolbar_height());
    fill(g_lay.x, g_lay.y, g_lay.w, TOOLBAR_H, UI_COLOR_HEADER);
    fill(g_lay.x, g_lay.y + TOOLBAR_H - 1, g_lay.w, 1, UI_COLOR_SURFACE_BORDER);
    for (int i = 0; i < B_COUNT; i++) {
        rect_t r = button_rect(i);
        float a = g_btn_anim[i];
        int enabled = 1, pressed;
        if (i == B_UNDO) enabled = doc != NULL && code_buffer_can_undo(&doc->buf);
        if (i == B_REDO) enabled = doc != NULL && code_buffer_can_redo(&doc->buf);
        if (i == B_SAVE) enabled = doc != NULL && doc_dirty(doc);
        if (i >= B_FIND && i != B_ZOOM_OUT && i != B_ZOOM_IN) enabled = doc != NULL;
        if (r.x + r.w > g_lay.x + g_lay.w - 150) break;
        if (g_buttons[i].gap_before) fill(r.x - 7, r.y + 5, 1, r.h - 10, UI_COLOR_SURFACE_BORDER);
        pressed = enabled && a > 0.5f && window_mouse_left_down() && in_rect(r, window_mouse_x(), window_mouse_y());
        if (enabled && a > 0.02f) {
            int inset = pressed ? 2 : 0;
            ui_kit_rect(r.x + inset, r.y + inset, r.w - inset * 2, r.h - inset * 2, 6,
                        UI_COLOR_SURFACE_CONTROL.r + (int)(10 * a), UI_COLOR_SURFACE_CONTROL.g + (int)(10 * a), UI_COLOR_SURFACE_CONTROL.b + (int)(12 * a));
        }
        {
            ui_color_t c = enabled ? (a > 0.4f ? UI_COLOR_ACCENT_BRIGHT : UI_COLOR_TEXT_PRIMARY) : UI_COLOR_TEXT_DISABLED;
            if (g_buttons[i].icon >= 0) {
                int size = pressed ? 15 : 17;
                icon_atlas_draw_tinted(g_buttons[i].icon, r.x + (r.w - size) / 2, r.y + (r.h - size) / 2 - (enabled && !pressed ? (int)(a * 1.0f) : 0), size, c.r, c.g, c.b);
            } else {
                int tw = ui_kit_text_width(g_buttons[i].label, 13);
                text_at(g_buttons[i].label, 13, r.x + (r.w - tw) / 2, text_center_y(r.y, r.h, 13), c);
            }
        }
    }
    window_set_clip_rect(g_lay.x, g_lay.y, g_lay.w, g_lay.h);
}

static void update_tab_controls(int press) {
    int mx = window_mouse_x(), my = window_mouse_y();
    float dt = window_get_delta_time();
    float target = g_tool_open ? 1.0f : 0.0f;
    g_tool_anim += (target - g_tool_anim) * (dt * 14.0f > 1.0f ? 1.0f : dt * 14.0f);
    if (g_tool_anim > 0.995f && g_tool_open) g_tool_anim = 1.0f;
    if (g_tool_anim < 0.005f && !g_tool_open) g_tool_anim = 0.0f;
    for (int i = 0; i < 3; i++) {
        rect_t r = tab_ctrl_rect(i);
        int active = i < tab_ctrl_count();
        int over = active && in_rect(r, mx, my);
        g_ctrl_anim[i] = ui_kit_approach(g_ctrl_anim[i], over ? 1.0f : 0.0f, 10.0f);
        if (over) window_set_cursor(4);
        if (over && press) {
            g_press_in_area = 0;
            if (i == 0) g_tool_open = !g_tool_open;
            else if (i == 1) do_zoom(1);
            else do_zoom(-1);
        }
    }
}

static void draw_tab_controls(void) {
    for (int i = 0; i < tab_ctrl_count(); i++) {
        rect_t r = tab_ctrl_rect(i);
        float a = g_ctrl_anim[i];
        int pressed = a > 0.5f && window_mouse_left_down() && in_rect(r, window_mouse_x(), window_mouse_y());
        ui_color_t c = a > 0.4f ? UI_COLOR_ACCENT_BRIGHT : UI_COLOR_TEXT_MUTED;
        if (a > 0.02f) {
            ui_color_t f = UI_COLOR_SURFACE_CONTROL;
            ui_kit_fill_corners(r.x, r.y, r.w, r.h, 6, 1, 1, f.r, f.g, f.b, (int)(a * 255.0f));
        }
        if (i == 0) {
            icon_atlas_draw_tinted(g_tool_open ? ICON_chevron_up : ICON_chevron_down, r.x + (r.w - 16) / 2, r.y + (r.h - 16) / 2 + (pressed ? 1 : 0), 16, c.r, c.g, c.b);
        } else {
            const char *label = i == 1 ? "A+" : "A-";
            int tw = ui_kit_text_width(label, 13);
            text_at(label, 13, r.x + (r.w - tw) / 2, text_center_y(r.y, r.h, 13) + (pressed ? 1 : 0), c);
        }
    }
}

static void draw_toolbar_title(doc_t *doc) {
    char info[200];
    int right = g_lay.x + g_lay.w - 12, w;
    if (doc == NULL || g_tool_anim < 0.95f) return;
    snprintf(info, sizeof(info), "%d %s", g_font_px, tr("px"));
    w = ui_kit_text_width(info, 12);
    if (g_lay.w > 700) text_at(info, 12, right - w, text_center_y(g_lay.y, TOOLBAR_H, 12), UI_COLOR_TEXT_FAINT);
}

static void draw_tooltip(void) {
    int x, y, w, h = 24;
    rect_t r;
    const char *tip;
    if (g_hot_button < 0 || window_pointer_is_touch() || window_ticks() - g_hot_tick < 450u) return;
    r = button_rect(g_hot_button);
    tip = g_buttons[g_hot_button].tip;
    w = ui_kit_text_width(tip, 12) + 18;
    x = r.x;
    if (x + w > g_lay.x + g_lay.w - 4) x = g_lay.x + g_lay.w - 4 - w;
    y = r.y + r.h + 6;
    ui_kit_round_box(x, y, w, h, 5, UI_COLOR_SURFACE_RAISED.r, UI_COLOR_SURFACE_RAISED.g, UI_COLOR_SURFACE_RAISED.b,
                     UI_COLOR_SURFACE_BORDER.r, UI_COLOR_SURFACE_BORDER.g, UI_COLOR_SURFACE_BORDER.b);
    text_at(tip, 12, x + 9, text_center_y(y, h, 12), UI_COLOR_TEXT_PRIMARY);
}

static void draw_field(rect_t r, const char *value, const char *placeholder, int active) {
    char fitted[160];
    int tw;
    ui_kit_round_box(r.x, r.y, r.w, r.h, 5, UI_COLOR_SURFACE_BASE.r, UI_COLOR_SURFACE_BASE.g, UI_COLOR_SURFACE_BASE.b,
                     active ? UI_COLOR_ACCENT_BRIGHT.r : UI_COLOR_SURFACE_BORDER.r,
                     active ? UI_COLOR_ACCENT_BRIGHT.g : UI_COLOR_SURFACE_BORDER.g,
                     active ? UI_COLOR_ACCENT_BRIGHT.b : UI_COLOR_SURFACE_BORDER.b);
    if (value[0] == '\0') {
        text_at(placeholder, 12, r.x + 9, text_center_y(r.y, r.h, 12), UI_COLOR_TEXT_DISABLED);
        tw = 0;
    } else {
        ui_kit_fit_text(value, 13, r.w - 20, fitted, sizeof(fitted));
        text_at(fitted, 13, r.x + 9, text_center_y(r.y, r.h, 13), UI_COLOR_TEXT_BRIGHT);
        tw = ui_kit_text_width(fitted, 13);
    }
    if (active && (window_ticks() / 530u) % 2u == 0u) fill(r.x + 10 + tw, r.y + 5, 1, r.h - 10, UI_COLOR_ACCENT_BRIGHT);
}

static void small_button(rect_t r, int icon, const char *label, int on) {
    int hover = in_rect(r, window_mouse_x(), window_mouse_y());
    int pressed = hover && window_mouse_left_down();
    ui_color_t bg = on ? UI_COLOR_BUTTON_BLUE : (hover ? UI_COLOR_SURFACE_BORDER : UI_COLOR_SURFACE_CONTROL);
    ui_kit_rect(r.x + (pressed ? 1 : 0), r.y + (pressed ? 1 : 0), r.w - (pressed ? 2 : 0), r.h - (pressed ? 2 : 0), 5, bg.r, bg.g, bg.b);
    if (icon >= 0) icon_atlas_draw_tinted(icon, r.x + (r.w - 14) / 2, r.y + (r.h - 14) / 2, 14, UI_COLOR_TEXT_PRIMARY.r, UI_COLOR_TEXT_PRIMARY.g, UI_COLOR_TEXT_PRIMARY.b);
    else {
        int tw = ui_kit_text_width(label, 12);
        text_at(label, 12, r.x + (r.w - tw) / 2, text_center_y(r.y, r.h, 12), on ? UI_COLOR_ON_ACCENT : UI_COLOR_TEXT_BRIGHT);
    }
}

static void draw_bar(void) {
    rect_t r[R_RECT_COUNT];
    char count[40];
    if (g_bar_mode == 0) return;
    bar_layout(r);
    fill(g_lay.x, g_lay.bar_y, g_lay.w, g_lay.bar_h, UI_COLOR_SURFACE_PANEL);
    fill(g_lay.x, g_lay.bar_y + g_lay.bar_h - 1, g_lay.w, 1, UI_COLOR_SURFACE_BORDER);
    if (g_bar_mode == 3) {
        char hint[64];
        text_at("Go to line", 13, g_lay.x + 10, text_center_y(r[R_GOTO_FIELD].y, r[R_GOTO_FIELD].h, 13), UI_COLOR_TEXT_MUTED);
        draw_field(r[R_GOTO_FIELD], g_goto, "line or line:column", g_field == 3);
        small_button(r[R_GOTO_BTN], -1, "Go", 1);
        if (cur() != NULL) {
            snprintf(hint, sizeof(hint), "1 - %d", code_buffer_line_count(&cur()->buf));
            text_at(hint, 12, r[R_GOTO_BTN].x + r[R_GOTO_BTN].w + 12, text_center_y(r[R_GOTO_BTN].y, r[R_GOTO_BTN].h, 12), UI_COLOR_TEXT_FAINT);
        }
        small_button(r[R_CLOSE], ICON_close, NULL, 0);
        return;
    }
    draw_field(r[R_FIND_FIELD], g_find, "Find", g_field == 1);
    if (g_find[0] == '\0') count[0] = '\0';
    else if (g_match_count == 0) snprintf(count, sizeof(count), "%s", tr("No results"));
    else snprintf(count, sizeof(count), "%d / %d", g_match_index > 0 ? g_match_index : 0, g_match_count);
    text_at(count, 12, r[R_COUNT_LABEL].x + 4, text_center_y(r[R_COUNT_LABEL].y, r[R_COUNT_LABEL].h, 12),
            g_find[0] != '\0' && g_match_count == 0 ? UI_COLOR_DANGER_SOFT : UI_COLOR_TEXT_MUTED);
    small_button(r[R_CASE], -1, "Aa", g_opt_case);
    small_button(r[R_WORD], -1, "ab", g_opt_word);
    small_button(r[R_PREV], ICON_chevron_up, NULL, 0);
    small_button(r[R_NEXT], ICON_chevron_down, NULL, 0);
    small_button(r[R_CLOSE], ICON_close, NULL, 0);
    if (g_bar_mode == 2) {
        draw_field(r[R_REPL_FIELD], g_replace, "Replace with", g_field == 2);
        small_button(r[R_REPL_ONE], -1, "Replace", 0);
        small_button(r[R_REPL_ALL], -1, "All", 0);
    }
}

static void draw_quick(void) {
    int mods = window_get_virtual_mods();
    if (!g_show_quick) return;
    fill(g_lay.x, g_lay.quick_y, g_lay.w, g_lay.quick_h, UI_COLOR_HEADER);
    fill(g_lay.x, g_lay.quick_y + g_lay.quick_h - 1, g_lay.w, 1, UI_COLOR_SURFACE_BORDER);
    for (int i = 0; i < QUICK_COUNT; i++) {
        const quick_key_t *k = &g_quick_keys[i];
        rect_t r;
        int pressed = g_quick_press == i;
        int active = (k->action == Q_CTRL && (mods & WINDOW_MOD_CTRL)) || (k->action == Q_SHIFT && (mods & WINDOW_MOD_SHIFT));
        ui_color_t bg = (pressed || active) ? UI_COLOR_BUTTON_BLUE : UI_COLOR_SURFACE_CONTROL;
        quick_rect(i, &r);
        ui_kit_rect(r.x, r.y + (pressed ? 1 : 0), r.w, r.h, 6, bg.r, bg.g, bg.b);
        if (k->action >= Q_LEFT && k->action <= Q_RIGHT) {
            int size = 16, ix = r.x + (r.w - size) / 2, iy = r.y + (r.h - size) / 2 + (pressed ? 1 : 0);
            double angle = k->action == Q_LEFT ? 180.0 : (k->action == Q_UP ? 270.0 : (k->action == Q_DOWN ? 90.0 : 0.0));
            icon_atlas_draw_rotated(ICON_arrow_right, ix, iy, size, angle);
        } else {
            int tw = ui_kit_text_width(k->label, 14);
            text_at(k->label, 14, r.x + (r.w - tw) / 2, text_center_y(r.y, r.h, 14) + (pressed ? 1 : 0), (pressed || active) ? UI_COLOR_ON_ACCENT : UI_COLOR_TEXT_BRIGHT);
        }
    }
}

static void draw_status(doc_t *doc) {
    char left[160], right[200];
    int line, col, rx;
    fill(g_lay.x, g_lay.status_y, g_lay.w, STATUS_H, UI_COLOR_HEADER);
    fill(g_lay.x, g_lay.status_y, g_lay.w, 1, UI_COLOR_SURFACE_BORDER);
    if (doc == NULL) return;
    line = cursor_line(doc) + 1;
    col = visual_column(doc, doc->cursor) + 1;
    if (has_selection(doc)) {
        size_t a, b;
        sel_range(doc, &a, &b);
        snprintf(right, sizeof(right), "%s %d:%d   %u %s   %s   %s   %d px", tr("Line"), line, col, (unsigned)(b - a), tr("selected"), doc->crlf ? "CRLF" : "LF", "UTF-8", g_font_px);
    } else {
        snprintf(right, sizeof(right), "%s %d:%d   %s %d   %s   %s   %d px", tr("Line"), line, col, tr("Spaces"), TAB_WIDTH, doc->crlf ? "CRLF" : "LF", "UTF-8", g_font_px);
    }
    rx = g_lay.x + g_lay.w - 12 - ui_kit_text_width(right, 12);
    text_at(right, 12, rx, text_center_y(g_lay.status_y, STATUS_H, 12), UI_COLOR_TEXT_MUTED);
    {
        const char *message = g_status;
        unsigned age = window_ticks() - g_status_tick;
        int errors = diagnostics_error_count(), warnings = diagnostics_warning_count();
        int x = g_lay.x + 12;
        if (strcmp(diagnostics_title() != NULL ? diagnostics_title() : "", doc->title) == 0) {
            if (errors > 0) {
                fill(x, g_lay.status_y + 9, 8, 8, UI_COLOR_DANGER);
                snprintf(left, sizeof(left), "%d", errors);
                text_at(left, 12, x + 13, text_center_y(g_lay.status_y, STATUS_H, 12), UI_COLOR_DANGER_SOFT);
                x += 13 + ui_kit_text_width(left, 12) + 14;
            }
            if (warnings > 0) {
                fill(x, g_lay.status_y + 9, 8, 8, UI_COLOR_WARNING);
                snprintf(left, sizeof(left), "%d", warnings);
                text_at(left, 12, x + 13, text_center_y(g_lay.status_y, STATUS_H, 12), UI_COLOR_WARNING_SOFT);
                x += 13 + ui_kit_text_width(left, 12) + 14;
            }
        }
        if (age < 6000u && x < rx - 80) {
            ui_kit_fit_text(message, 12, rx - x - 20, left, sizeof(left));
            text_at(left, 12, x, text_center_y(g_lay.status_y, STATUS_H, 12), UI_COLOR_ACCENT_BRIGHT);
        }
    }
}

static void tabs_prepare(void);

#define PLUS_SIZE 14
#define PLUS_MARGIN 8

static int tabs_width(int w, int controls) { return w - controls - PLUS_SIZE - PLUS_MARGIN * 2; }

static rect_t plus_rect(int x, int w, int controls) {
    int limit = x + w - controls - PLUS_MARGIN - PLUS_SIZE;
    int px = ui_tabs_end_x(&g_doc_tabs, x, tabs_width(w, controls)) + 4;
    rect_t r;
    if (px > limit) px = limit;
    r.x = px - 3;
    r.y = g_lay.tab_y + 3;
    r.w = PLUS_SIZE + 6;
    r.h = PLUS_SIZE + 6;
    return r;
}

static void draw_plus(int x, int w, int controls) {
    rect_t r = plus_rect(x, w, controls);
    int tab_h = g_tabs_ready ? g_doc_tabs.style.height : 28;
    int py = g_lay.tab_y + (tab_h - PLUS_SIZE) / 2;
    if (in_rect(r, window_mouse_x(), window_mouse_y())) {
        ui_color_t f = UI_COLOR_SURFACE_CONTROL;
        ui_kit_fill_corners(r.x - 1, py - 4, PLUS_SIZE + 8, PLUS_SIZE + 8, 5, 1, 1, f.r, f.g, f.b, 255);
    }
    icon_atlas_draw(ICON_add, r.x + 3, py, PLUS_SIZE);
}

static void update_plus(int x, int w, int controls, int press) {
    rect_t r = plus_rect(x, w, controls);
    if (!in_rect(r, window_mouse_x(), window_mouse_y())) return;
    window_set_cursor(4);
    if (press) { g_press_in_area = 0; new_doc(); }
}

static void empty_button_rects(int x, int y, int w, int h, rect_t *create, rect_t *open) {
    int cw = ui_kit_button_width("New script"), ow = ui_kit_button_width("Open file");
    int total = cw + 12 + ow;
    int by = y + h / 2 + 8;
    create->x = x + (w - total) / 2; create->y = by; create->w = cw; create->h = UI_KIT_BUTTON_H;
    open->x = create->x + cw + 12; open->y = by; open->w = ow; open->h = UI_KIT_BUTTON_H;
}

static void update_empty(int x, int y, int w, int h) {
    int mx = window_mouse_x(), my = window_mouse_y();
    int press = window_mouse_left_just_pressed();
    rect_t create, open;
    g_has_focus = 0;
    g_field = 0;
    g_bar_mode = 0;
    tabs_prepare();
    compute_layout(x, y, w, h);
    ui_tabs_update(&g_doc_tabs, x, g_lay.tab_y, tabs_width(w, 0));
    update_plus(x, w, 0, press);
    empty_button_rects(x, g_lay.tab_y, w, h - (g_lay.tab_y - y), &create, &open);
    if (in_rect(create, mx, my) || in_rect(open, mx, my)) window_set_cursor(4);
    if (press && in_rect(create, mx, my)) new_doc();
    else if (press && in_rect(open, mx, my)) open_file_dialog();
    global_shortcuts();
}

static void draw_empty(int x, int y, int w, int h) {
    rect_t create, open;
    const char *message = "No script open";
    int size = 15, tw;
    tabs_prepare();
    compute_layout(x, y, w, h);
    fill(x, y, w, h, UI_COLOR_SURFACE_BASE);
    window_set_clip_rect(x, y, w, h);
    ui_tabs_draw(&g_doc_tabs, x, g_lay.tab_y, tabs_width(w, 0));
    draw_plus(x, w, 0);
    empty_button_rects(x, g_lay.tab_y, w, h - (g_lay.tab_y - y), &create, &open);
    tw = ui_kit_text_width(message, size);
    text_at(message, size, x + (w - tw) / 2, create.y - 34, UI_COLOR_TEXT_MUTED);
    ui_kit_button("New script", create.x, create.y, create.w, create.h, 1, 1);
    ui_kit_button("Open file", open.x, open.y, open.w, open.h, 1, 0);
    window_clear_clip_rect();
}

static void tabs_prepare(void) {
    ui_tab_item_t items[MAX_DOCS];
    if (!g_tabs_ready) {
        ui_tabs_style_t style = ui_tabs_default_style();
        ui_tabs_init(&g_doc_tabs, MAX_DOCS, &style);
        g_tabs_ready = 1;
    }
    for (int i = 0; i < g_doc_count; i++) {
        snprintf(g_tab_labels[i], sizeof(g_tab_labels[i]), "%s%s", g_docs[i]->title, doc_dirty(g_docs[i]) ? " \xE2\x80\xA2" : "");
        items[i].label = g_tab_labels[i];
        items[i].closable = 1;
    }
    ui_tabs_set_items(&g_doc_tabs, items, g_doc_count);
    ui_tabs_set_selected(&g_doc_tabs, g_doc_active);
}

static void submit_diagnostics(doc_t *doc) {
    unsigned now = window_ticks();
    if (doc->path[0] == '\0') return;
    if (doc->diag_valid && doc->diag_revision == doc->buf.revision) return;
    if (now - doc->edit_tick < 400u && doc->diag_valid) return;
    diagnostics_submit(doc->path, doc->title, doc->buf.text, doc->buf.length);
    doc->diag_revision = doc->buf.revision;
    doc->diag_valid = 1;
}

void code_editor_update(int x, int y, int w, int h) {
    doc_t *doc;
    int mx = window_mouse_x(), my = window_mouse_y();
    int press = window_mouse_left_just_pressed(), down = window_mouse_left_down();
    int released = g_prev_down && !down;
    int inside, popup_press = 0, wheel_step;
    rect_t whole = { x, y, w, h };
    if (!g_active) return;
    if (!ensure_doc()) { update_empty(x, y, w, h); return; }
    g_show_quick = window_pointer_is_touch() && g_has_focus;
    tabs_prepare();
    compute_layout(x, y, w, h);
    doc = cur();
    inside = in_rect(whole, mx, my);

    if (press && !inside) {
        window_set_virtual_mods(0);
        g_has_focus = 0;
        g_field = 0;
        completion_close();
        window_stop_text_input();
    }

    update_tab_controls(press);
    compute_layout(x, y, w, h);
    ui_tabs_update(&g_doc_tabs, x, g_lay.tab_y, tabs_width(w, tab_ctrl_total()));
    update_plus(x, w, tab_ctrl_total(), press);
    {
        int close_index = ui_tabs_close_clicked_index(&g_doc_tabs);
        int clicked = ui_tabs_clicked_index(&g_doc_tabs);
        if (close_index >= 0) { close_doc(close_index); doc = cur(); if (doc == NULL) return; }
        else if (clicked >= 0 && clicked != g_doc_active) { switch_doc(clicked); completion_close(); doc = cur(); }
    }

    if (press && inside) {
        rect_t toolbar = { x, y, w, toolbar_height() };
        if (in_rect(toolbar, mx, my)) g_press_in_area = 0;
    }
    update_toolbar(press);
    doc = cur();
    if (doc == NULL) return;
    update_bar(press);
    update_quick(press, down, released);
    popup_press = update_popup_mouse(doc, press);
    if (popup_press) press = 0;

    {
        rect_t area = { x, g_lay.top, w, g_view_h };
        int over_popup = 0, px, py, pw, ph, rows;
        if (g_cand_count > 0 && popup_geometry(&px, &py, &pw, &ph, &rows)) {
            rect_t pr = { px, py, pw, ph };
            over_popup = in_rect(pr, mx, my);
        }
        if (!popup_press && !over_popup) update_mouse_in_code(doc, press && in_rect(area, mx, my), down, released);
        else if (released) { g_press_in_area = 0; g_selecting = 0; }
        if (inside && in_rect(area, mx, my) && !over_popup && (window_ctrl_held() || window_shift_held())) {
            int wheel = window_mouse_wheel_delta();
            if (wheel != 0) {
                if (window_ctrl_held()) do_zoom(wheel > 0 ? 1 : -1);
                else { doc->scroll_x -= wheel * g_char_w32 * 4 / 32; if (doc->scroll_x < 0) doc->scroll_x = 0; }
            }
        }
        wheel_step = (window_ctrl_held() || window_shift_held() || over_popup) ? 0 : g_line_h * 3;
    }

    handle_pinch();

    {
        int content_h = code_buffer_line_count(&doc->buf) * g_line_h + g_view_h / 2;
        int before = doc->scroll_y;
        if (!down && g_fling_vy != 0.0f) {
            float dt = window_get_delta_time();
            doc->scroll_y += (int)(g_fling_vy * dt);
            g_fling_vy -= g_fling_vy * (dt * 4.0f > 1.0f ? 1.0f : dt * 4.0f);
            if (g_fling_vy < 40.0f && g_fling_vy > -40.0f) g_fling_vy = 0.0f;
            g_follow_cursor = 0;
        }
        before = doc->scroll_y;
        ui_scrollbar_update(&doc->scroll_y, &g_vdrag, x + w - UI_SCROLLBAR_WIDTH, UI_SCROLLBAR_WIDTH, g_lay.top, g_view_h, content_h, wheel_step);
        if (doc->scroll_y != before) g_follow_cursor = 0;
        if (doc->scroll_y < 0) doc->scroll_y = 0;
        if (doc->scroll_y > content_h - g_view_h) doc->scroll_y = content_h - g_view_h > 0 ? content_h - g_view_h : 0;
    }

    if (g_has_focus) {
        window_start_text_input();
        global_shortcuts();
        doc = cur();
        if (doc == NULL) { g_prev_down = down; return; }
        if (g_field != 0) field_keys();
        else if (!window_pointer_is_touch() || g_has_focus) edit_input();
        doc = cur();
        if (doc == NULL) { g_prev_down = down; return; }
        if (g_bar_mode != 0) matches_refresh();
    }

    update_matching_bracket();
    signature_refresh();
    if (g_follow_cursor && g_has_focus) { follow_cursor(doc); g_follow_cursor = 0; }
    if (doc->scroll_y < 0) doc->scroll_y = 0;
    submit_diagnostics(doc);
    g_prev_down = down;
}

void code_editor_draw(int x, int y, int w, int h) {
    doc_t *doc;
    if (!g_active) return;
    if (!ensure_doc()) { draw_empty(x, y, w, h); return; }
    tabs_prepare();
    compute_layout(x, y, w, h);
    doc = cur();
    if (doc == NULL) return;
    fill(x, y, w, h, UI_COLOR_SURFACE_BASE);
    draw_code_area(doc);
    ui_scrollbar_draw(doc->scroll_y, x + w - UI_SCROLLBAR_WIDTH, UI_SCROLLBAR_WIDTH, g_lay.top, g_view_h,
                      code_buffer_line_count(&doc->buf) * g_line_h + g_view_h / 2);
    window_set_clip_rect(x, y, w, h);
    draw_bar();
    draw_quick();
    draw_toolbar(doc);
    draw_toolbar_title(doc);
    ui_tabs_draw(&g_doc_tabs, x, g_lay.tab_y, tabs_width(w, tab_ctrl_total()));
    draw_plus(x, w, tab_ctrl_total());
    draw_tab_controls();
    draw_status(doc);
    draw_signature(doc);
    draw_popup();
    draw_tooltip();
    window_clear_clip_rect();
}

void code_editor_set_active(int active) {
    active = active != 0;
    if (g_active && !active) {
        g_has_focus = 0;
        g_field = 0;
        completion_close();
        window_stop_text_input();
    }
    g_active = active;
}

int code_editor_open_path(const char *path) {
    doc_t *doc;
    if (path == NULL || path[0] == '\0') return 0;
    for (int i = 0; i < g_doc_count; i++) {
        if (strcmp(g_docs[i]->path, path) == 0) { switch_doc(i); g_active = 1; return 1; }
    }
    if (g_doc_count == 1 && g_docs[0]->path[0] == '\0' && !doc_dirty(g_docs[0]) && g_docs[0]->buf.length == 0) {
        doc = g_docs[0];
        if (!load_doc(doc, path)) return 0;
        switch_doc(0);
        slots_reset();
        return 1;
    }
    if (g_doc_count >= MAX_DOCS) { set_status("Too many open files"); return 0; }
    doc = doc_create();
    if (doc == NULL) return 0;
    if (!load_doc(doc, path)) { doc_destroy(doc); return 0; }
    g_docs[g_doc_count++] = doc;
    switch_doc(g_doc_count - 1);
    g_active = 1;
    return 1;
}

int code_editor_doc_count(void) { return g_doc_count; }

int code_editor_doc_active(void) { return g_doc_active; }

const char *code_editor_doc_path(int index) {
    return index >= 0 && index < g_doc_count ? g_docs[index]->path : "";
}

void code_editor_doc_caret(int index, int *line, int *column) {
    *line = 1;
    *column = 1;
    if (index < 0 || index >= g_doc_count) return;
    doc_t *doc = g_docs[index];
    *line = cursor_line(doc) + 1;
    *column = visual_column(doc, doc->cursor) + 1;
}

void code_editor_doc_set_caret(int index, int line, int column) {
    if (index < 0 || index >= g_doc_count) return;
    doc_t *doc = g_docs[index];
    int total = code_buffer_line_count(&doc->buf);
    if (line < 1) line = 1;
    if (line > total) line = total;
    size_t start = code_buffer_line_start(&doc->buf, line - 1);
    size_t end = code_buffer_line_end(&doc->buf, line - 1);
    size_t position = column > 1 ? position_for_column(doc, line - 1, column - 1) : start;
    if (position > end) position = end;
    doc->cursor = doc->anchor = position;
    doc->preferred_col = -1;
    int top = (line - 1) * g_line_h - g_view_h / 3;
    doc->scroll_y = top > 0 ? top : 0;
}

void code_editor_goto(int line, int column) {
    doc_t *doc;
    int total;
    size_t start, end, position;
    if (!ensure_doc()) return;
    doc = cur();
    total = code_buffer_line_count(&doc->buf);
    if (line < 1) line = 1;
    if (line > total) line = total;
    start = code_buffer_line_start(&doc->buf, line - 1);
    end = code_buffer_line_end(&doc->buf, line - 1);
    position = column > 1 ? position_for_column(doc, line - 1, column - 1) : start;
    if (position > end) position = end;
    doc->cursor = doc->anchor = position;
    doc->preferred_col = -1;
    g_follow_cursor = 1;
    g_has_focus = 1;
    g_active = 1;
    g_last_kind = 0;
    {
        int top = (line - 1) * g_line_h - g_view_h / 3;
        doc->scroll_y = top > 0 ? top : 0;
    }
    window_start_text_input();
}

int code_editor_is_dirty(void) {
    for (int i = 0; i < g_doc_count; i++) if (doc_dirty(g_docs[i])) return 1;
    return 0;
}

const char *code_editor_current_path(void) {
    doc_t *doc = cur();
    return doc != NULL ? doc->path : "";
}

int code_editor_has_focus(void) { return g_has_focus && g_active; }

int code_editor_save_current(int allow_dialog) {
    int saved = 0;
    for (int i = 0; i < g_doc_count; i++) {
        doc_t *doc = g_docs[i];
        if (!doc_dirty(doc)) continue;
        if (doc->path[0] != '\0') { if (save_doc(doc, doc->path)) saved++; }
        else if (allow_dialog && doc == cur()) { open_save_dialog(doc, 0); }
    }
    return saved;
}

void code_editor_poll(void) {
    close_scene_result_t result = close_scene_dialog_consume_result(CLOSE_SCENE_TARGET_SCRIPT);
    int index = close_scene_dialog_get_tab_index();
    if (result == CLOSE_SCENE_RESULT_NONE || index < 0 || index >= g_doc_count) return;
    if (result == CLOSE_SCENE_RESULT_DONT_SAVE) {
        remove_doc(index);
    } else if (result == CLOSE_SCENE_RESULT_SAVE) {
        doc_t *doc = g_docs[index];
        if (doc->path[0] != '\0') { if (save_doc(doc, doc->path)) remove_doc(index); }
        else open_save_dialog(doc, 1);
    }
}

void code_editor_close_all(void) {
    for (int i = 0; i < g_doc_count; i++) doc_destroy(g_docs[i]);
    g_doc_count = 0;
    g_doc_active = -1;
    g_has_focus = 0;
    g_field = 0;
    g_bar_mode = 0;
    slots_reset();
    completion_close();
}

void code_editor_shutdown(void) {
    code_editor_close_all();
    numbers_reset();
    if (g_tabs_ready) { ui_tabs_shutdown(&g_doc_tabs); g_tabs_ready = 0; }
    code_complete_shutdown();
    diagnostics_shutdown();
    window_stop_text_input();
}
