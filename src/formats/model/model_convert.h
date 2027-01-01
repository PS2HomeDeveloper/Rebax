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

#ifndef MODEL_CONVERT_H
#define MODEL_CONVERT_H

#include "formats/model/model_scene.h"
#include "formats/model/rpm/rpm_format.h"

int model_convert_format_count(void);
const char *model_convert_format_name(int format);
const char *model_convert_format_extension(int format);
int model_convert_format_of(const char *path);
int model_convert_platform(int format);
int model_convert_inspect(const char *source, rpm_info_t *info);

typedef struct {
    int extract_images;
    rpm_choice_t choice;
} model_convert_options_t;

void model_convert_options_default(int target, model_convert_options_t *options);
int model_convert_run(const char *source, int target, const model_convert_options_t *options, char *out_path, int out_size, model_report_t *report);

#endif
