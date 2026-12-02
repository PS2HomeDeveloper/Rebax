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

#include <math.h>
#include "scene/transform_math.h"

static void rotation_matrix(float rx, float ry, float rz, float m[9]) {
    float cx = cosf(rx), sx = sinf(rx), cy = cosf(ry), sy = sinf(ry), cz = cosf(rz), sz = sinf(rz);
    m[0] = cz * cy; m[1] = cz * sy * sx - sz * cx; m[2] = cz * sy * cx + sz * sx;
    m[3] = sz * cy; m[4] = sz * sy * sx + cz * cx; m[5] = sz * sy * cx - cz * sx;
    m[6] = -sy;     m[7] = cy * sx;                m[8] = cy * cx;
}

static void multiply(const float a[9], const float b[9], float out[9]) {
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            out[r * 3 + c] = a[r * 3] * b[c] + a[r * 3 + 1] * b[3 + c] + a[r * 3 + 2] * b[6 + c];
}

void transform3d_to_world(const float parent[9], float local[9]) {
    float rp[9], rl[9], rw[9];
    rotation_matrix(parent[3], parent[4], parent[5], rp);
    rotation_matrix(local[3], local[4], local[5], rl);
    multiply(rp, rl, rw);
    float x = local[0] * parent[6], y = local[1] * parent[7], z = local[2] * parent[8];
    float wx = parent[0] + rp[0] * x + rp[1] * y + rp[2] * z;
    float wy = parent[1] + rp[3] * x + rp[4] * y + rp[5] * z;
    float wz = parent[2] + rp[6] * x + rp[7] * y + rp[8] * z;
    float ry = asinf(-rw[6] > 1.0f ? 1.0f : (-rw[6] < -1.0f ? -1.0f : -rw[6]));
    float rx, rz;
    if (fabsf(rw[6]) > 0.99999f) { rx = 0.0f; rz = atan2f(-rw[1], rw[4]); }
    else { rx = atan2f(rw[7], rw[8]); rz = atan2f(rw[3], rw[0]); }
    local[0] = wx; local[1] = wy; local[2] = wz;
    local[3] = rx; local[4] = ry; local[5] = rz;
    local[6] *= parent[6]; local[7] *= parent[7]; local[8] *= parent[8];
}

void transform3d_world_position_to_local(const float parent[9], const float world[3], float local[3]) {
    float rp[9];
    rotation_matrix(parent[3], parent[4], parent[5], rp);
    float dx = world[0] - parent[0], dy = world[1] - parent[1], dz = world[2] - parent[2];
    float x = rp[0] * dx + rp[3] * dy + rp[6] * dz;
    float y = rp[1] * dx + rp[4] * dy + rp[7] * dz;
    float z = rp[2] * dx + rp[5] * dy + rp[8] * dz;
    local[0] = fabsf(parent[6]) > 0.0001f ? x / parent[6] : x;
    local[1] = fabsf(parent[7]) > 0.0001f ? y / parent[7] : y;
    local[2] = fabsf(parent[8]) > 0.0001f ? z / parent[8] : z;
}
