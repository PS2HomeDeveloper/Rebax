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

#include "filesystem/config_file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "filesystem/rebax_fs.h"

int config_file_read(const char *path, size_t max_bytes, config_file_line_fn on_line, void *user) {
    FILE *file = fopen(path, "rb");
    if (file == NULL) return CONFIG_FILE_MISSING;
    char *text = malloc(max_bytes + 1);
    if (text == NULL) { fclose(file); return CONFIG_FILE_MISSING; }
    size_t got = fread(text, 1, max_bytes + 1, file);
    fclose(file);
    if (got > max_bytes) { free(text); return CONFIG_FILE_TOO_LARGE; }
    text[got] = '\0';
    char *save = NULL;
    for (char *line = strtok_r(text, "\r\n", &save); line != NULL; line = strtok_r(NULL, "\r\n", &save)) {
        char *eq = strchr(line, '=');
        if (eq == NULL) continue;
        *eq = '\0';
        on_line(line, eq + 1, user);
    }
    free(text);
    return CONFIG_FILE_OK;
}

void config_file_writer_init(config_file_writer_t *writer) {
    writer->data = NULL;
    writer->size = 0;
    writer->capacity = 0;
}

static int reserve(config_file_writer_t *writer, size_t extra) {
    if (writer->size + extra + 1 <= writer->capacity) return 1;
    size_t capacity = writer->capacity != 0 ? writer->capacity : 512;
    while (capacity < writer->size + extra + 1) capacity *= 2;
    char *grown = realloc(writer->data, capacity);
    if (grown == NULL) return 0;
    writer->data = grown;
    writer->capacity = capacity;
    return 1;
}

void config_file_writer_text(config_file_writer_t *writer, const char *key, const char *value) {
    if (value == NULL) value = "";
    size_t key_length = strlen(key), value_length = strlen(value);
    if (!reserve(writer, key_length + value_length + 2)) return;
    memcpy(writer->data + writer->size, key, key_length);
    writer->size += key_length;
    writer->data[writer->size++] = '=';
    memcpy(writer->data + writer->size, value, value_length);
    writer->size += value_length;
    writer->data[writer->size++] = '\n';
    writer->data[writer->size] = '\0';
}

void config_file_writer_int(config_file_writer_t *writer, const char *key, int value) {
    char text[16];
    snprintf(text, sizeof(text), "%d", value);
    config_file_writer_text(writer, key, text);
}

int config_file_writer_save(config_file_writer_t *writer, const char *path) {
    static const char empty[] = "";
    return rebax_fs_write_atomic(path, writer->data != NULL ? writer->data : empty, writer->size);
}

void config_file_writer_free(config_file_writer_t *writer) {
    free(writer->data);
    config_file_writer_init(writer);
}
