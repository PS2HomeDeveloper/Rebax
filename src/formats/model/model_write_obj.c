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

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "filesystem/rebax_fs.h"
#include "formats/model/model_flatten.h"
#include "formats/model/model_write.h"

typedef struct {
    char *text;
    size_t length;
    size_t capacity;
} text_t;

typedef struct {
    text_t body;
    int base_vertex;
    int base_uv;
    int base_normal;
    int failed;
    int has_uv;
    int has_normal;
    const model_scene_t *scene;
} obj_t;

static int text_reserve(text_t *text, size_t extra) {
    if (text->length + extra + 1 > text->capacity) {
        size_t capacity = text->capacity == 0 ? 4096 : text->capacity;
        char *grown;
        while (capacity < text->length + extra + 1) capacity *= 2;
        grown = (char *)realloc(text->text, capacity);
        if (grown == NULL) return 0;
        text->text = grown;
        text->capacity = capacity;
    }
    return 1;
}


static void text_printf(text_t *text, const char *format, ...) {
    char line[1024];
    int length;
    va_list args;
    va_start(args, format);
    length = vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (length < 0) return;
    if ((size_t)length >= sizeof(line)) length = (int)sizeof(line) - 1;
    if (!text_reserve(text, (size_t)length)) return;
    memcpy(text->text + text->length, line, (size_t)length);
    text->length += (size_t)length;
    text->text[text->length] = '\0';
}

static void safe_name(const char *name, char *out, int size) {
    int i = 0;
    for (; name[i] != '\0' && i < size - 1; i++) out[i] = (name[i] == ' ' || name[i] == '\t') ? '_' : name[i];
    out[i] = '\0';
    if (i == 0) snprintf(out, (size_t)size, "object");
}

static void write_texture_line(text_t *mtl, const char *keyword, const model_scene_t *scene, const model_texture_t *slot) {
    const model_image_t *image;
    if (slot->image < 0 || slot->image >= scene->image_count) return;
    image = &scene->images[slot->image];
    text_printf(mtl, "%s ", keyword);
    if (slot->offset[0] != 0.0f || slot->offset[1] != 0.0f) text_printf(mtl, "-o %g %g 0 ", slot->offset[0], slot->offset[1]);
    if (slot->scale[0] != 1.0f || slot->scale[1] != 1.0f) text_printf(mtl, "-s %g %g 1 ", slot->scale[0], slot->scale[1]);
    if (!slot->repeat_u || !slot->repeat_v) text_printf(mtl, "-clamp on ");
    text_printf(mtl, "%s\n", image->path[0] != '\0' ? image->path : image->name);
}

static void write_materials(const model_scene_t *scene, text_t *mtl) {
    int i;
    text_printf(mtl, "# Rebax\n");
    for (i = 0; i < scene->material_count; i++) {
        const model_material_t *m = &scene->materials[i];
        char name[MODEL_NAME_MAX];
        float shininess = m->roughness > 0.001f ? 2.0f / (m->roughness * m->roughness) - 2.0f : 1000.0f;
        safe_name(m->name, name, sizeof(name));
        text_printf(mtl, "newmtl %s_%d\n", name, i);
        text_printf(mtl, "Kd %g %g %g\n", m->base_color[0], m->base_color[1], m->base_color[2]);
        text_printf(mtl, "Ke %g %g %g\n", m->emissive[0], m->emissive[1], m->emissive[2]);
        text_printf(mtl, "Ns %g\n", shininess < 0.0f ? 0.0f : shininess);
        text_printf(mtl, "d %g\n", m->base_color[3]);
        write_texture_line(mtl, "map_Kd", scene, &m->slots[MODEL_SLOT_BASE]);
        write_texture_line(mtl, "map_Bump", scene, &m->slots[MODEL_SLOT_NORMAL]);
        write_texture_line(mtl, "map_Ke", scene, &m->slots[MODEL_SLOT_EMISSIVE]);
        text_printf(mtl, "\n");
    }
}

static void emit_primitive(void *user, int node, const model_mesh_t *mesh, const model_primitive_t *p, const float *positions, const float *normals) {
    obj_t *obj = (obj_t *)user;
    char name[MODEL_NAME_MAX];
    int v, i;
    (void)mesh;
    if (obj->failed) return;
    safe_name(obj->scene->nodes[node].name, name, sizeof(name));
    text_printf(&obj->body, "o %s\n", name);
    for (v = 0; v < p->vertex_count; v++) text_printf(&obj->body, "v %.6g %.6g %.6g\n", positions[v * 3], positions[v * 3 + 1], positions[v * 3 + 2]);
    if (p->uv0 != NULL)
        for (v = 0; v < p->vertex_count; v++) text_printf(&obj->body, "vt %.6g %.6g\n", p->uv0[v * 2], 1.0f - p->uv0[v * 2 + 1]);
    if (normals != NULL)
        for (v = 0; v < p->vertex_count; v++) text_printf(&obj->body, "vn %.6g %.6g %.6g\n", normals[v * 3], normals[v * 3 + 1], normals[v * 3 + 2]);
    if (p->material >= 0 && p->material < obj->scene->material_count) {
        char material[MODEL_NAME_MAX];
        safe_name(obj->scene->materials[p->material].name, material, sizeof(material));
        text_printf(&obj->body, "usemtl %s_%d\n", material, p->material);
    }
    for (i = 0; i + 2 < p->index_count; i += 3) {
        int k;
        text_printf(&obj->body, "f");
        for (k = 0; k < 3; k++) {
            int index = (int)p->indices[i + k];
            int vi = obj->base_vertex + index + 1;
            if (p->uv0 != NULL && normals != NULL) text_printf(&obj->body, " %d/%d/%d", vi, obj->base_uv + index + 1, obj->base_normal + index + 1);
            else if (p->uv0 != NULL) text_printf(&obj->body, " %d/%d", vi, obj->base_uv + index + 1);
            else if (normals != NULL) text_printf(&obj->body, " %d//%d", vi, obj->base_normal + index + 1);
            else text_printf(&obj->body, " %d", vi);
        }
        text_printf(&obj->body, "\n");
    }
    obj->base_vertex += p->vertex_count;
    if (p->uv0 != NULL) obj->base_uv += p->vertex_count;
    if (normals != NULL) obj->base_normal += p->vertex_count;
}

int model_write_obj(const model_scene_t *scene, const char *path, model_report_t *report) {
    obj_t obj;
    text_t mtl;
    char mtl_path[MODEL_PATH_MAX], mtl_name[MODEL_NAME_MAX];
    char *dot;
    const char *slash;
    int ok;
    memset(&obj, 0, sizeof(obj));
    memset(&mtl, 0, sizeof(mtl));
    obj.scene = scene;
    snprintf(mtl_path, sizeof(mtl_path), "%s", path);
    dot = strrchr(mtl_path, '.');
    if (dot != NULL) *dot = '\0';
    strncat(mtl_path, ".mtl", sizeof(mtl_path) - strlen(mtl_path) - 1);
    slash = strrchr(mtl_path, '/');
    if (slash == NULL) slash = strrchr(mtl_path, '\\');
    snprintf(mtl_name, sizeof(mtl_name), "%s", slash != NULL ? slash + 1 : mtl_path);
    text_printf(&obj.body, "# Rebax\n");
    if (scene->material_count > 0) text_printf(&obj.body, "mtllib %s\n", mtl_name);
    model_flatten(scene, emit_primitive, &obj);
    write_materials(scene, &mtl);
    if (scene->skin_count > 0 || scene->animation_count > 0) model_report_add(report, "OBJ cannot store bones or animation; the model was saved in its starting pose");
    if (scene->light_count > 0) model_report_add(report, "OBJ cannot store lights; they were left out");
    ok = obj.body.text != NULL && rebax_fs_write_atomic(path, obj.body.text, obj.body.length);
    if (ok && scene->material_count > 0) ok = mtl.text != NULL && rebax_fs_write_atomic(mtl_path, mtl.text, mtl.length);
    free(obj.body.text);
    free(mtl.text);
    return ok;
}
