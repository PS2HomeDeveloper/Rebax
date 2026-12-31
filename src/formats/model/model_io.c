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

#include "formats/model/model_io.h"

unsigned char *model_io_read(const char *path, size_t *size) {
    FILE *file = fopen(path, "rb");
    unsigned char *data;
    long length;
    if (file == NULL) return NULL;
    fseek(file, 0, SEEK_END);
    length = ftell(file);
    fseek(file, 0, SEEK_SET);
    if (length <= 0) {
        fclose(file);
        return NULL;
    }
    data = (unsigned char *)malloc((size_t)length + 1);
    if (data == NULL) {
        fclose(file);
        return NULL;
    }
    if (fread(data, 1, (size_t)length, file) != (size_t)length) {
        free(data);
        fclose(file);
        return NULL;
    }
    fclose(file);
    data[length] = 0;
    *size = (size_t)length;
    return data;
}

void model_io_directory(const char *path, char *out, int size) {
    const char *slash = strrchr(path, '/');
    const char *back = strrchr(path, '\\');
    size_t n;
    if (back != NULL && (slash == NULL || back > slash)) slash = back;
    n = slash != NULL ? (size_t)(slash - path) : 0;
    if (n >= (size_t)size) n = (size_t)size - 1;
    memcpy(out, path, n);
    out[n] = '\0';
}

void model_io_join(const char *directory, const char *relative, char *out, int size) {
    if (directory[0] == '\0') snprintf(out, (size_t)size, "%s", relative);
    else snprintf(out, (size_t)size, "%s/%s", directory, relative);
}
