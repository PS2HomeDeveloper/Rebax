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

#ifndef CONFIG_FILE_H
#define CONFIG_FILE_H

#include <stddef.h>

#define CONFIG_FILE_MISSING 0
#define CONFIG_FILE_OK 1
#define CONFIG_FILE_TOO_LARGE (-1)

typedef void (*config_file_line_fn)(const char *key, const char *value, void *user);

int config_file_read(const char *path, size_t max_bytes, config_file_line_fn on_line, void *user);

typedef struct {
    char *data;
    size_t size;
    size_t capacity;
} config_file_writer_t;

void config_file_writer_init(config_file_writer_t *writer);
void config_file_writer_text(config_file_writer_t *writer, const char *key, const char *value);
void config_file_writer_int(config_file_writer_t *writer, const char *key, int value);
int config_file_writer_save(config_file_writer_t *writer, const char *path);
void config_file_writer_free(config_file_writer_t *writer);

#endif
