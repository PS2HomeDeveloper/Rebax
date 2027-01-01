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


#include <string.h>

#include "formats/model/rpm/rpm_internal.h"

unsigned rpm_rd_u16(const unsigned char *p) {
    return (unsigned)p[0] | ((unsigned)p[1] << 8);
}

unsigned rpm_rd_u32(const unsigned char *p) {
    return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
}

int rpm_rd_i16(const unsigned char *p) {
    return (int)(short)rpm_rd_u16(p);
}

float rpm_rd_f32(const unsigned char *p) {
    unsigned bits = rpm_rd_u32(p);
    float value;
    memcpy(&value, &bits, 4);
    return value;
}

int rpm_range_ok(size_t total, size_t offset, size_t count, size_t stride) {
    if (offset > total) return 0;
    if (stride != 0 && count > (total - offset) / stride) return 0;
    return 1;
}

int rpm_file_open(const unsigned char *data, size_t size, rpm_file_t *file) {
    unsigned magic;
    int i, count;
    memset(file, 0, sizeof(*file));
    if (data == NULL || size < 16) return 0;
    magic = rpm_rd_u32(data);
    if (magic == RPM_MAGIC_PS1) file->platform = RPM_PLATFORM_PS1;
    else if (magic == RPM_MAGIC_PS2) file->platform = RPM_PLATFORM_PS2;
    else return 0;
    if (rpm_rd_u16(data + 4) != RPM_VERSION) return 0;
    count = (int)rpm_rd_u16(data + 6);
    if (count > 16 || !rpm_range_ok(size, 16, (size_t)count, 16)) return 0;
    file->flags = rpm_rd_u32(data + 12);
    for (i = 0; i < count; i++) {
        const unsigned char *entry = data + 16 + (size_t)i * 16;
        size_t offset = rpm_rd_u32(entry + 4), length = rpm_rd_u32(entry + 8);
        if (offset > size || length > size - offset) return 0;
        file->sections[i].id = rpm_rd_u32(entry);
        file->sections[i].data = data + offset;
        file->sections[i].size = length;
        file->sections[i].info = rpm_rd_u32(entry + 12);
    }
    file->count = count;
    {
        const rpm_view_t *strings = rpm_file_section(file, RPM_SECTION_STRINGS);
        if (strings != NULL && strings->size > 0 && strings->data[strings->size - 1] == 0) {
            file->strings = (const char *)strings->data;
            file->strings_size = strings->size;
        }
    }
    return 1;
}

const rpm_view_t *rpm_file_section(const rpm_file_t *file, unsigned id) {
    int i;
    for (i = 0; i < file->count; i++) if (file->sections[i].id == id) return &file->sections[i];
    return NULL;
}

const char *rpm_file_string(const rpm_file_t *file, unsigned offset) {
    if (file->strings == NULL || offset >= file->strings_size) return "";
    return file->strings + offset;
}
