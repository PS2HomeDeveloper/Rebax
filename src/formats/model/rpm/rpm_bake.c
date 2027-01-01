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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "formats/model/model_flatten.h"
#include "formats/model/model_math.h"
#include "formats/model/rpm/rpm_internal.h"

#define AMBIENT 0.25f

typedef struct {
    int type;
    float color[3];
    float intensity;
    float range;
    float cos_inner;
    float cos_outer;
    float position[3];
    float direction[3];
} baked_light_t;

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

int rpm_bake_lights(const model_scene_t *scene, rpm_collected_t *collected) {
    baked_light_t *lights = (baked_light_t *)calloc((size_t)(scene->node_count > 0 ? scene->node_count : 1), sizeof(baked_light_t));
    float *world = (float *)malloc(sizeof(float) * 16 * (size_t)(scene->node_count > 0 ? scene->node_count : 1));
    int count = 0, n, s, v, k;
    float strongest = 0.0f;
    if (lights == NULL || world == NULL || !model_flatten_world_matrices(scene, world)) {
        free(lights);
        free(world);
        return 0;
    }
    for (n = 0; n < scene->node_count; n++) {
        const model_node_t *node = &scene->nodes[n];
        const model_light_t *source;
        baked_light_t *light;
        float length;
        if (node->light < 0 || node->light >= scene->light_count) continue;
        source = &scene->lights[node->light];
        light = &lights[count++];
        light->type = source->type;
        memcpy(light->color, source->color, sizeof(light->color));
        light->intensity = source->intensity > 0.0f ? source->intensity : 0.0f;
        light->range = source->range;
        light->cos_inner = cosf(source->inner_angle);
        light->cos_outer = cosf(source->outer_angle > 0.0f ? source->outer_angle : 0.7853982f);
        light->position[0] = world[n * 16 + 12];
        light->position[1] = world[n * 16 + 13];
        light->position[2] = world[n * 16 + 14];
        light->direction[0] = -world[n * 16 + 8];
        light->direction[1] = -world[n * 16 + 9];
        light->direction[2] = -world[n * 16 + 10];
        length = sqrtf(light->direction[0] * light->direction[0] + light->direction[1] * light->direction[1] + light->direction[2] * light->direction[2]);
        if (length > 1e-12f) for (k = 0; k < 3; k++) light->direction[k] /= length;
        if (light->intensity > strongest) strongest = light->intensity;
    }
    free(world);
    if (count == 0) {
        free(lights);
        return 0;
    }
    if (strongest <= 0.0f) strongest = 1.0f;
    for (s = 0; s < collected->soup_count; s++) {
        rpm_soup_t *soup = &collected->soups[s];
        for (v = 0; v < soup->vertex_count; v++) {
            const float *p = soup->position + v * 3, *nrm = soup->normal + v * 3;
            float sum[3] = { 0.0f, 0.0f, 0.0f };
            for (n = 0; n < count; n++) {
                const baked_light_t *light = &lights[n];
                float to[3], diffuse, attenuation = 1.0f, strength = light->intensity / strongest;
                if (light->type == MODEL_LIGHT_DIRECTIONAL) {
                    to[0] = -light->direction[0]; to[1] = -light->direction[1]; to[2] = -light->direction[2];
                } else {
                    float distance;
                    to[0] = light->position[0] - p[0]; to[1] = light->position[1] - p[1]; to[2] = light->position[2] - p[2];
                    distance = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
                    if (distance > 1e-12f) for (k = 0; k < 3; k++) to[k] /= distance;
                    if (light->range > 0.0f) attenuation = clampf(1.0f - distance / light->range, 0.0f, 1.0f);
                    if (light->type == MODEL_LIGHT_SPOT) {
                        float cone = -(to[0] * light->direction[0] + to[1] * light->direction[1] + to[2] * light->direction[2]);
                        float span = light->cos_inner - light->cos_outer;
                        attenuation *= span > 1e-6f ? clampf((cone - light->cos_outer) / span, 0.0f, 1.0f) : (cone >= light->cos_outer ? 1.0f : 0.0f);
                    }
                }
                diffuse = nrm[0] * to[0] + nrm[1] * to[1] + nrm[2] * to[2];
                if (diffuse < 0.0f) diffuse = 0.0f;
                for (k = 0; k < 3; k++) sum[k] += diffuse * attenuation * strength * light->color[k];
            }
            for (k = 0; k < 3; k++) soup->color[v * 4 + k] *= AMBIENT + (1.0f - AMBIENT) * clampf(sum[k], 0.0f, 1.0f);
        }
    }
    free(lights);
    return 1;
}

static void sample_values(const model_channel_t *channel, float time, int width, float *out) {
    int i, last = channel->key_count - 1;
    if (last < 0) return;
    if (time <= channel->times[0] || last == 0) {
        memcpy(out, channel->values, sizeof(float) * (size_t)width);
        return;
    }
    if (time >= channel->times[last]) {
        memcpy(out, channel->values + last * width, sizeof(float) * (size_t)width);
        return;
    }
    for (i = 0; i < last && channel->times[i + 1] < time; i++) {}
    {
        const float *a = channel->values + i * width, *b = channel->values + (i + 1) * width;
        float span = channel->times[i + 1] - channel->times[i], t = span > 1e-9f ? (time - channel->times[i]) / span : 0.0f;
        if (channel->interpolation == MODEL_INTERP_STEP) memcpy(out, a, sizeof(float) * (size_t)width);
        else if (width == 4) model_math_quat_slerp(a, b, t, out);
        else for (i = 0; i < width; i++) out[i] = a[i] + (b[i] - a[i]) * t;
    }
}

static float animation_length(const model_animation_t *animation) {
    float length = animation->duration;
    int c;
    for (c = 0; c < animation->channel_count; c++) {
        const model_channel_t *channel = &animation->channels[c];
        if (channel->key_count > 0 && channel->times[channel->key_count - 1] > length) length = channel->times[channel->key_count - 1];
    }
    return length;
}

int rpm_sample_clips(const model_scene_t *scene, const rpm_bones_t *bones, int fps, rpm_clip_t **clips_out, int *count_out, int *ignored_channels) {
    rpm_clip_t *clips;
    int a, c, b, f;
    *clips_out = NULL;
    *count_out = 0;
    *ignored_channels = 0;
    if (bones->count == 0 || scene->animation_count == 0) return 1;
    clips = (rpm_clip_t *)calloc((size_t)scene->animation_count, sizeof(rpm_clip_t));
    if (clips == NULL) return 0;
    for (a = 0; a < scene->animation_count; a++) {
        const model_animation_t *animation = &scene->animations[a];
        rpm_clip_t *clip = &clips[a];
        const model_channel_t **table = (const model_channel_t **)calloc((size_t)bones->count * 3, sizeof(model_channel_t *));
        float length = animation_length(animation);
        int used = 0;
        if (table == NULL) { rpm_clips_free(clips, scene->animation_count); return 0; }
        for (c = 0; c < animation->channel_count; c++) {
            const model_channel_t *channel = &animation->channels[c];
            int bone = channel->node >= 0 && channel->node < scene->node_count ? bones->node_to_bone[channel->node] : -1;
            if (bone < 0 || channel->path < 0 || channel->path > 2 || channel->key_count <= 0) { (*ignored_channels)++; continue; }
            table[bone * 3 + channel->path] = channel;
            used++;
        }
        if (used == 0) { free(table); continue; }
        snprintf(clip->name, sizeof(clip->name), "%s", animation->name);
        clip->fps = (float)fps;
        clip->duration = length;
        clip->frame_count = (int)floorf(length * (float)fps + 0.5f) + 1;
        if (clip->frame_count < 2) clip->frame_count = 2;
        clip->pose = (float *)malloc(sizeof(float) * RPM_POSE_FLOATS * (size_t)clip->frame_count * (size_t)bones->count);
        if (clip->pose == NULL) { free(table); rpm_clips_free(clips, scene->animation_count); return 0; }
        for (f = 0; f < clip->frame_count; f++) {
            float time = (float)f / (float)fps;
            if (time > length) time = length;
            for (b = 0; b < bones->count; b++) {
                const model_node_t *node = &scene->nodes[bones->node[b]];
                float *pose = clip->pose + ((size_t)f * (size_t)bones->count + (size_t)b) * RPM_POSE_FLOATS;
                memcpy(pose, node->translation, sizeof(float) * 3);
                memcpy(pose + 3, node->rotation, sizeof(float) * 4);
                memcpy(pose + 7, node->scale, sizeof(float) * 3);
                if (table[b * 3] != NULL) sample_values(table[b * 3], time, 3, pose);
                if (table[b * 3 + 1] != NULL) sample_values(table[b * 3 + 1], time, 4, pose + 3);
                if (table[b * 3 + 2] != NULL) sample_values(table[b * 3 + 2], time, 3, pose + 7);
            }
        }
        free(table);
    }
    *clips_out = clips;
    *count_out = scene->animation_count;
    return 1;
}

void rpm_clips_free(rpm_clip_t *clips, int count) {
    int i;
    if (clips == NULL) return;
    for (i = 0; i < count; i++) free(clips[i].pose);
    free(clips);
}
