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
 * Licensed under the MIT License.
 * See the LICENSE file for details.
 */


#include <stddef.h>
#include <stdlib.h>
#include <psxgte.h>
#include <psxgpu.h>
#include <inline_c.h>
#define REBAX_SHAPE3D_USE_PSX_TRIG 1
#include "node_interface.h"
#include "shape3d.h"
#include "engine_context.h"
#include "rebax.h"
#include "rebax_shape3d.h"
#include "rebax_texture.h"
/* @EXPORT_UNITS: rebax_texture */

#define SHAPE3D_UNIT 256
#define SHAPE3D_OT_SHIFT 5
#define SHAPE3D_OT_LENGTH 1024

static float shape3d_sqrt(float value) {
    float guess;
    int step;
    if (value <= 0.0f) return 0.0f;
    guess = value > 1.0f ? value : 1.0f;
    for (step = 0; step < 12; step++) guess = 0.5f * (guess + value / guess);
    return guess;
}

static void shape3d_free_mesh(shape3d_instance_t *shape) {
    free(shape->vertices);
    free(shape->triangles);
    free(shape->edges);
    free(shape->normals);
    free(shape->uvs);
    free(shape->uv_bytes);
    shape->uvs = NULL;
    shape->uv_bytes = NULL;
    shape->vertices = NULL;
    shape->triangles = NULL;
    shape->edges = NULL;
    shape->normals = NULL;
    shape->vertex_count = shape->triangle_count = shape->edge_count = 0;
}

static void shape3d_build_mesh(shape3d_instance_t *shape) {
    int kind = shape->shape;
    int detail, i;
    float *source;
    SVECTOR *vertices;
    SVECTOR *normals;
    if (kind < 0 || kind >= SHAPE3D_COUNT) kind = SHAPE3D_CUBE;
    detail = shape3d_detail(kind, shape->detail);
    if (shape->vertices != NULL && shape->built_shape == kind && shape->built_detail == detail) return;
    shape3d_free_mesh(shape);
    shape3d_counts(kind, detail, &shape->vertex_count, &shape->triangle_count, &shape->edge_count);
    source = (float *)malloc(sizeof(float) * 3 * (size_t)shape->vertex_count);
    vertices = (SVECTOR *)malloc(sizeof(SVECTOR) * (size_t)shape->vertex_count);
    normals = (SVECTOR *)malloc(sizeof(SVECTOR) * (size_t)shape->triangle_count);
    shape->triangles = (unsigned short *)malloc(sizeof(unsigned short) * 3 * (size_t)shape->triangle_count);
    shape->edges = (unsigned short *)malloc(sizeof(unsigned short) * 2 * (size_t)shape->edge_count);
    if (!source || !vertices || !normals || !shape->triangles || !shape->edges) {
        free(source);
        free(vertices);
        free(normals);
        shape3d_free_mesh(shape);
        return;
    }
    shape3d_build(kind, detail, source, shape->triangles, shape->edges);
    if (shape->base_color_image != NULL && shape->base_color_image[0] != '\0') {
        shape->uvs = (float *)malloc(sizeof(float) * 6 * (size_t)shape->triangle_count);
        if (shape->uvs != NULL) shape3d_corner_uvs(kind, source, shape->triangles, shape->triangle_count, shape->uvs);
    }
    shape->texture_state = 0;
    shape->tim = NULL;
    for (i = 0; i < shape->vertex_count; i++) {
        vertices[i].vx = (short)(source[i * 3] * 4096.0f);
        vertices[i].vy = (short)(source[i * 3 + 1] * 4096.0f);
        vertices[i].vz = (short)(source[i * 3 + 2] * 4096.0f);
        vertices[i].pad = 0;
    }
    for (i = 0; i < shape->triangle_count; i++) {
        const float *a = source + shape->triangles[i * 3] * 3;
        const float *b = source + shape->triangles[i * 3 + 1] * 3;
        const float *c = source + shape->triangles[i * 3 + 2] * 3;
        float ex = b[0] - a[0], ey = b[1] - a[1], ez = b[2] - a[2];
        float fx = c[0] - a[0], fy = c[1] - a[1], fz = c[2] - a[2];
        float nx = ey * fz - ez * fy, ny = ez * fx - ex * fz, nz = ex * fy - ey * fx;
        float length = shape3d_sqrt(nx * nx + ny * ny + nz * nz);
        if (length < 0.000001f) length = 1.0f;
        normals[i].vx = (short)(nx / length * 4096.0f);
        normals[i].vy = (short)(ny / length * 4096.0f);
        normals[i].vz = (short)(nz / length * 4096.0f);
        normals[i].pad = 0;
    }
    free(source);
    shape->vertices = (void *)vertices;
    shape->normals = (void *)normals;
    shape->built_shape = kind;
    shape->built_detail = detail;
}

void shape3d_init(void *self) {
    shape3d_instance_t *shape = (shape3d_instance_t *)self;
    shape->vertices = NULL;
    shape->triangles = NULL;
    shape->edges = NULL;
    shape->normals = NULL;
    shape->uvs = NULL;
    shape->uv_bytes = NULL;
    shape->tim = NULL;
    shape->texture_state = 0;
    shape->vertex_count = shape->triangle_count = shape->edge_count = 0;
    shape->built_shape = -1;
    shape->built_detail = -1;
    shape3d_build_mesh(shape);
}

static int shape3d_texture(shape3d_instance_t *shape) {
    if (shape->texture_state == 0) {
        shape->texture_state = 2;
        if (shape->uvs != NULL) shape->tim = rebax_texture_get(shape->base_color_image);
        if (shape->tim != NULL) {
            int count = shape->triangle_count * 6, i;
            shape->uv_bytes = (unsigned char *)malloc((size_t)count);
            if (shape->uv_bytes != NULL) {
                int last_u = shape->tim->width - 1, last_v = shape->tim->height - 1;
                for (i = 0; i < count; i += 2) {
                    int u = (int)(shape->uvs[i] * (float)last_u), v = (int)(shape->uvs[i + 1] * (float)last_v);
                    shape->uv_bytes[i] = (unsigned char)(u < 0 ? 0 : (u > last_u ? last_u : u));
                    shape->uv_bytes[i + 1] = (unsigned char)((v < 0 ? 0 : (v > last_v ? last_v : v)) + shape->tim->v);
                }
                shape->texture_state = 1;
            }
        }
        free(shape->uvs);
        shape->uvs = NULL;
    }
    return shape->texture_state == 1;
}

void shape3d_update(void *self, float delta_time) {
    (void)self;
    (void)delta_time;
}

static void shape3d_rotation_fixed(float rx, float ry, float rz, int m[9]) {
    int ax = (int)(rx * 651.8986f) & 4095, ay = (int)(ry * 651.8986f) & 4095, az = (int)(rz * 651.8986f) & 4095;
    int sx = isin(ax), cx = icos(ax), sy = isin(ay), cy = icos(ay), sz = isin(az), cz = icos(az);
    int czsy = (cz * sy) >> 12, szsy = (sz * sy) >> 12;
    m[0] = (cz * cy) >> 12;
    m[1] = ((czsy * sx) >> 12) - ((sz * cx) >> 12);
    m[2] = ((czsy * cx) >> 12) + ((sz * sx) >> 12);
    m[3] = (sz * cy) >> 12;
    m[4] = ((szsy * sx) >> 12) + ((cz * cx) >> 12);
    m[5] = ((szsy * cx) >> 12) - ((cz * sx) >> 12);
    m[6] = -sy;
    m[7] = (cy * sx) >> 12;
    m[8] = (cy * cx) >> 12;
}

void shape3d_draw(void *self) {
    shape3d_instance_t *shape = (shape3d_instance_t *)self;
    ps1_engine_context_t *context = ps1_engine_context();
    float camera_position[3], camera_rotation[3], field_of_view, near_plane, far_plane;
    int camera_matrix[9], model_matrix[9], view_matrix[9], scale[3], light_model[3];
    int focal, half_fov, i, j, k, p, zero_depth;
    MATRIX gte_matrix, light_matrix, color_matrix;
    SVECTOR *vertices, *normals;
    SVECTOR origin = { 0, 0, 0, 0 };
    int translation[3];
    int base_r, base_g, base_b;
    static const int light_world[3] = { 1429, 3473, 1634 };
    if (!shape->visible || context == NULL) return;
    shape3d_build_mesh(shape);
    if (shape->vertices == NULL) return;
    vertices = (SVECTOR *)shape->vertices;
    normals = (SVECTOR *)shape->normals;
    rebax_camera3d_get(camera_position, camera_rotation, &field_of_view, &near_plane, &far_plane);
    shape3d_rotation_fixed(camera_rotation[0], camera_rotation[1], camera_rotation[2], camera_matrix);
    shape3d_rotation_fixed(shape->rotation_x, shape->rotation_y, shape->rotation_z, model_matrix);
    scale[0] = (int)(shape->scale_x * 4096.0f);
    scale[1] = (int)(shape->scale_y * 4096.0f);
    scale[2] = (int)(shape->scale_z * 4096.0f);
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            int sum = 0;
            for (k = 0; k < 3; k++) sum += (camera_matrix[k * 3 + i] * model_matrix[k * 3 + j]) >> 12;
            view_matrix[i * 3 + j] = ((sum * scale[j]) >> 12) >> 4;
        }
    }
    for (j = 0; j < 3; j++) {
        view_matrix[3 + j] = -view_matrix[3 + j];
        view_matrix[6 + j] = -view_matrix[6 + j];
    }
    for (i = 0; i < 3; i++) {
        int sum = 0;
        for (k = 0; k < 3; k++) {
            float delta = (k == 0 ? shape->position_x : (k == 1 ? shape->position_y : shape->position_z)) - camera_position[k];
            sum += (camera_matrix[k * 3 + i] * (int)(delta * (float)SHAPE3D_UNIT)) >> 12;
        }
        translation[i] = i == 0 ? sum : -sum;
    }
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++) gte_matrix.m[i][j] = (short)view_matrix[i * 3 + j];
    gte_matrix.t[0] = translation[0];
    gte_matrix.t[1] = translation[1];
    gte_matrix.t[2] = translation[2];
    half_fov = (int)(field_of_view * 5.68889f);
    focal = isin(half_fov) > 0 ? (context->height / 2) * icos(half_fov) / isin(half_fov) : context->height;
    if (focal < 1) focal = 1;
    if (focal > 65535) focal = 65535;
    gte_SetGeomOffset(context->width / 2, context->height / 2);
    gte_SetGeomScreen(focal);
    gte_SetRotMatrix(&gte_matrix);
    gte_SetTransMatrix(&gte_matrix);
    base_r = (shape->color >> 16) & 255;
    base_g = (shape->color >> 8) & 255;
    base_b = shape->color & 255;
    if (shape->wireframe) {
        gte_ldv3(&origin, &origin, &origin);
        gte_rtpt();
        gte_avsz3();
        gte_stotz(&zero_depth);
        zero_depth >>= SHAPE3D_OT_SHIFT;
        if (zero_depth <= 0 || zero_depth >= SHAPE3D_OT_LENGTH) return;
        for (i = 0; i < shape->edge_count; i++) {
            LINE_F2 *line = (LINE_F2 *)ps1_engine_primitive(context, zero_depth, sizeof(LINE_F2));
            if (line == NULL) return;
            setLineF2(line);
            gte_ldv0(&vertices[shape->edges[i * 2]]);
            gte_rtps();
            gte_stsxy(&line->x0);
            gte_ldv0(&vertices[shape->edges[i * 2 + 1]]);
            gte_rtps();
            gte_stsxy(&line->x1);
            setRGB0(line, base_r, base_g, base_b);
        }
        return;
    }
    for (i = 0; i < 3; i++) {
        int sum = 0;
        for (k = 0; k < 3; k++) sum += (light_world[k] * model_matrix[k * 3 + i]) >> 12;
        light_model[i] = sum;
    }
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++) {
            light_matrix.m[i][j] = i == 0 ? (short)light_model[j] : 0;
            color_matrix.m[i][j] = j == 0 ? 2800 : 0;
        }
    gte_SetLightMatrix(&light_matrix);
    gte_SetColorMatrix(&color_matrix);
    gte_SetBackColor(80, 80, 80);
    if (shape3d_texture(shape)) {
        const ps1_tim_image_t *tim = shape->tim;
        unsigned short page = getTPage(tim->mode, 0, tim->image.x, tim->image.y);
        for (i = 0; i < shape->triangle_count; i++) {
            POLY_FT3 *poly;
            const unsigned char *uv = shape->uv_bytes + i * 6;
            gte_ldv3(&vertices[shape->triangles[i * 3]], &vertices[shape->triangles[i * 3 + 1]], &vertices[shape->triangles[i * 3 + 2]]);
            gte_rtpt();
            gte_nclip();
            gte_stopz(&p);
            if (p >= 0) continue;
            gte_avsz3();
            gte_stotz(&p);
            p >>= SHAPE3D_OT_SHIFT;
            if (p <= 0 || p >= SHAPE3D_OT_LENGTH) continue;
            poly = (POLY_FT3 *)ps1_engine_primitive(context, p, sizeof(POLY_FT3));
            if (poly == NULL) return;
            setPolyFT3(poly);
            gte_stsxy3(&poly->x0, &poly->x1, &poly->x2);
            poly->r0 = (unsigned char)base_r;
            poly->g0 = (unsigned char)base_g;
            poly->b0 = (unsigned char)base_b;
            gte_ldrgb(&poly->r0);
            gte_ldv0(&normals[i]);
            gte_nccs();
            gte_strgb(&poly->r0);
            poly->r0 >>= 1;
            poly->g0 >>= 1;
            poly->b0 >>= 1;
            setUV3(poly, uv[0], uv[1], uv[2], uv[3], uv[4], uv[5]);
            poly->tpage = page;
            if (tim->has_clut) setClut(poly, tim->clut.x, tim->clut.y);
            else poly->clut = 0;
        }
        return;
    }
    for (i = 0; i < shape->triangle_count; i++) {
        POLY_F3 *poly;
        gte_ldv3(&vertices[shape->triangles[i * 3]], &vertices[shape->triangles[i * 3 + 1]], &vertices[shape->triangles[i * 3 + 2]]);
        gte_rtpt();
        gte_nclip();
        gte_stopz(&p);
        if (p >= 0) continue;
        gte_avsz3();
        gte_stotz(&p);
        p >>= SHAPE3D_OT_SHIFT;
        if (p <= 0 || p >= SHAPE3D_OT_LENGTH) continue;
        poly = (POLY_F3 *)ps1_engine_primitive(context, p, sizeof(POLY_F3));
        if (poly == NULL) return;
        setPolyF3(poly);
        gte_stsxy3(&poly->x0, &poly->x1, &poly->x2);
        poly->r0 = (unsigned char)base_r;
        poly->g0 = (unsigned char)base_g;
        poly->b0 = (unsigned char)base_b;
        gte_ldrgb(&poly->r0);
        gte_ldv0(&normals[i]);
        gte_nccs();
        gte_strgb(&poly->r0);
    }
}

void shape3d_destroy(void *self) {
    shape3d_free_mesh((shape3d_instance_t *)self);
}

static const node_property_t shape3d_properties[] = {
    { "Position X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Position Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Position Z", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Rotation X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_ANGLE, NULL, "Transform", 1 },
    { "Rotation Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_ANGLE, NULL, "Transform", 1 },
    { "Rotation Z", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_ANGLE, NULL, "Transform", 1 },
    { "Scale X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Scale Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Scale Z", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Transform", 1 },
    { "Shape", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_ENUM, "Cube|Sphere|Cylinder|Cone|Pyramid|Plane|Torus|Import model", "Shape", 0 },
    { "Detail", NODE_PROPERTY_TYPE_INT, { .i = 16 }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Shape", 0, "Shape=1,2,3,6" },
    { "Model", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 2, NODE_PROPERTY_KIND_DEFAULT, NULL, "Shape", 0, "Shape=7" },
    { "Color", NODE_PROPERTY_TYPE_INT, { .i = 16777215 }, 0, NODE_PROPERTY_KIND_COLOR, NULL, "Appearance", 2 },
    { "Wireframe", NODE_PROPERTY_TYPE_INT, { .i = 0 }, 0, NODE_PROPERTY_KIND_BOOL, NULL, "Appearance", 2 },
    { "Visible", NODE_PROPERTY_TYPE_INT, { .i = 1 }, 0, NODE_PROPERTY_KIND_BOOL, NULL, "Appearance", 2 },
    { "Base Color Image", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 1, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Base Color", 3 },
    { "Base Color Tile X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Base Color", 3, "Base Color Image=*" },
    { "Base Color Tile Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Base Color", 3, "Base Color Image=*" },
    { "Base Color Offset X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Base Color", 3, "Base Color Image=*" },
    { "Base Color Offset Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Base Color", 3, "Base Color Image=*" },
    { "Normal Image", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 3, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Normal", 3 },
    { "Normal Tile X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Normal", 3, "Normal Image=*" },
    { "Normal Tile Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Normal", 3, "Normal Image=*" },
    { "Normal Offset X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Normal", 3, "Normal Image=*" },
    { "Normal Offset Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Normal", 3, "Normal Image=*" },
    { "Roughness Image", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 3, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Roughness", 3 },
    { "Roughness Tile X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Roughness", 3, "Roughness Image=*" },
    { "Roughness Tile Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Roughness", 3, "Roughness Image=*" },
    { "Roughness Offset X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Roughness", 3, "Roughness Image=*" },
    { "Roughness Offset Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Roughness", 3, "Roughness Image=*" },
    { "Metallic Image", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 3, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Metallic", 3 },
    { "Metallic Tile X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Metallic", 3, "Metallic Image=*" },
    { "Metallic Tile Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Metallic", 3, "Metallic Image=*" },
    { "Metallic Offset X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Metallic", 3, "Metallic Image=*" },
    { "Metallic Offset Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Metallic", 3, "Metallic Image=*" },
    { "Occlusion Image", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 3, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Occlusion", 3 },
    { "Occlusion Tile X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Occlusion", 3, "Occlusion Image=*" },
    { "Occlusion Tile Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Occlusion", 3, "Occlusion Image=*" },
    { "Occlusion Offset X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Occlusion", 3, "Occlusion Image=*" },
    { "Occlusion Offset Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Occlusion", 3, "Occlusion Image=*" },
    { "Emission Image", NODE_PROPERTY_TYPE_STRING, { .s = "" }, 3, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Emission", 3 },
    { "Emission Tile X", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Emission", 3, "Emission Image=*" },
    { "Emission Tile Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 1.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Emission", 3, "Emission Image=*" },
    { "Emission Offset X", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Emission", 3, "Emission Image=*" },
    { "Emission Offset Y", NODE_PROPERTY_TYPE_FLOAT, { .f = 0.0f }, 0, NODE_PROPERTY_KIND_DEFAULT, NULL, "Textures/Emission", 3, "Emission Image=*" }
};
static const size_t shape3d_offsets[] = {
    offsetof(shape3d_instance_t, position_x),
    offsetof(shape3d_instance_t, position_y),
    offsetof(shape3d_instance_t, position_z),
    offsetof(shape3d_instance_t, rotation_x),
    offsetof(shape3d_instance_t, rotation_y),
    offsetof(shape3d_instance_t, rotation_z),
    offsetof(shape3d_instance_t, scale_x),
    offsetof(shape3d_instance_t, scale_y),
    offsetof(shape3d_instance_t, scale_z),
    offsetof(shape3d_instance_t, shape),
    offsetof(shape3d_instance_t, detail),
    offsetof(shape3d_instance_t, model),
    offsetof(shape3d_instance_t, color),
    offsetof(shape3d_instance_t, wireframe),
    offsetof(shape3d_instance_t, visible),
    offsetof(shape3d_instance_t, base_color_image),
    offsetof(shape3d_instance_t, base_color_tile_x),
    offsetof(shape3d_instance_t, base_color_tile_y),
    offsetof(shape3d_instance_t, base_color_offset_x),
    offsetof(shape3d_instance_t, base_color_offset_y),
    offsetof(shape3d_instance_t, normal_image),
    offsetof(shape3d_instance_t, normal_tile_x),
    offsetof(shape3d_instance_t, normal_tile_y),
    offsetof(shape3d_instance_t, normal_offset_x),
    offsetof(shape3d_instance_t, normal_offset_y),
    offsetof(shape3d_instance_t, roughness_image),
    offsetof(shape3d_instance_t, roughness_tile_x),
    offsetof(shape3d_instance_t, roughness_tile_y),
    offsetof(shape3d_instance_t, roughness_offset_x),
    offsetof(shape3d_instance_t, roughness_offset_y),
    offsetof(shape3d_instance_t, metallic_image),
    offsetof(shape3d_instance_t, metallic_tile_x),
    offsetof(shape3d_instance_t, metallic_tile_y),
    offsetof(shape3d_instance_t, metallic_offset_x),
    offsetof(shape3d_instance_t, metallic_offset_y),
    offsetof(shape3d_instance_t, occlusion_image),
    offsetof(shape3d_instance_t, occlusion_tile_x),
    offsetof(shape3d_instance_t, occlusion_tile_y),
    offsetof(shape3d_instance_t, occlusion_offset_x),
    offsetof(shape3d_instance_t, occlusion_offset_y),
    offsetof(shape3d_instance_t, emission_image),
    offsetof(shape3d_instance_t, emission_tile_x),
    offsetof(shape3d_instance_t, emission_tile_y),
    offsetof(shape3d_instance_t, emission_offset_x),
    offsetof(shape3d_instance_t, emission_offset_y)
};
const node_interface_t shape3d_interface = {
    shape3d_init, shape3d_update, shape3d_draw, shape3d_destroy,
    shape3d_properties, (sizeof(shape3d_properties) / sizeof(shape3d_properties[0])),
    sizeof(shape3d_instance_t), shape3d_offsets
};

/* @NODE type=NODE_TYPE_SHAPE_3D name=Shape3D icon=shape3d properties=shape3d_properties */
