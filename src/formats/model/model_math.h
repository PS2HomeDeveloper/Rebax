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

#ifndef MODEL_MATH_H
#define MODEL_MATH_H

void model_math_quat_normalize(float q[4]);
void model_math_quat_slerp(const float a[4], const float b[4], float t, float out[4]);
void model_math_quat_to_matrix(const float q[4], float m[9]);
void model_math_matrix_to_quat(const float m[9], float q[4]);
void model_math_decompose(const float m[16], float translation[3], float rotation[4], float scale[3]);
void model_math_compose(const float translation[3], const float rotation[4], const float scale[3], float m[16]);
void model_math_multiply(const float *a, const float *b, float *out);
int model_math_invert(const float *m, float *out);

#endif
