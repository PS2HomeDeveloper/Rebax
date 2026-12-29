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
#include <strings.h>
#include <ctype.h>
#include <sys/stat.h>
#include <dirent.h>
#include "project/current_project.h"
#include "formats/image_formats.h"
#include "exporters/common/export_internal.h"
#include "filesystem/rebax_fs.h"
#include "exporters/common/node_source.h"
#include "formats/tim/tim_codec.h"
#pragma GCC diagnostic ignored "-Wformat-truncation"
#define MAX_EXTRA_FLAGS EXPORT_MAX_EXTRA_FLAGS

/* ------------------------------------------------------------
 * Scans g_nodes_src_dir for filenames matching the node types used
 * (the "@NODE ... name=<X>" line in each .c file) - and copies
 * the file (+ its .h if present) to the export build folder. Returns 1 if
 * every used type matched an actual file, 0 if at least one type
 * had no file (a real error - a project node without an export source) */

/* Additional libraries/include paths (non-core) that the copied node files
 * declare themselves via @EXPORT_LIBS/@EXPORT_INCLUDES comments
 * anywhere in their file - with no knowledge of the library or node name in the
 * exporter code itself. This means: a future node that needs a new target SDK
 * library (audio, network...) declares its requirement in its own file - the
 * exporter needs no changes at all */

static void add_unique_flag(char list[][512], int *count, const char *value) {
    for (int i = 0; i < *count; i++) {
        if (strcmp(list[i], value) == 0) return;
    }
    if (*count >= MAX_EXTRA_FLAGS) return;
    strncpy(list[*count], value, 511);
    list[*count][511] = '\0';
    (*count)++;
}

/* Reads a line of the form "... @EXPORT_LIBS: <flags> ..." (a regular C
 * comment; everything after ":" is taken literally up to the first "*" (for
 * block comments) or the end of line) and adds it to the corresponding array -
 * making no assumptions about any particular node or library */
static void scan_line_for_marker(const char *line, const char *marker,
                                  char list[][512], int *count) {
    const char *p = strstr(line, marker);
    if (p == NULL) return;
    p += strlen(marker);
    while (*p == ' ' || *p == '\t') p++;

    char value[160];
    strncpy(value, p, sizeof(value) - 1);
    value[sizeof(value) - 1] = '\0';

    char *end_comment = strstr(value, "*/");
    if (end_comment != NULL) *end_comment = '\0';

    size_t vlen = strlen(value);
    while (vlen > 0 && (value[vlen - 1] == ' ' || value[vlen - 1] == '\t'
                         || value[vlen - 1] == '\n' || value[vlen - 1] == '\r')) {
        value[--vlen] = '\0';
    }
    if (vlen > 0) add_unique_flag(list, count, value);
}

/* Scans a single source file (i.e. a file we copied for export) for
 * @EXPORT_LIBS/@EXPORT_INCLUDES comments and records them. Called for every
 * .c/.h file actually copied - no exceptions, no prior knowledge of its contents */
static void scan_content_for_export_flags(char *content) {

    char *save = NULL;
    char *line = strtok_r(content, "\n", &save);
    while (line != NULL) {
        scan_line_for_marker(line, "@EXPORT_LIBS:", g_extra_libs, &g_extra_libs_count);
        scan_line_for_marker(line, "@EXPORT_INCLUDES:", g_extra_incs, &g_extra_incs_count);
        if (strstr(line, "#include \"image_loader.h\"") != NULL) {
            g_needs_image_loader = 1;
        }
        if (strstr(line, "#include \"engine_context.h\"") != NULL) {
            g_needs_engine_context_stub = 1;
        }
        line = strtok_r(NULL, "\n", &save);
    }
    free(content);
}

void export_scan_file_for_export_flags(const char *path) {
    long size = 0;
    char *content = export_read_whole_file(path, &size);
    if (content == NULL) return;
    scan_content_for_export_flags(content);
}

static void scan_node_source_for_export_flags(const char *name) {
    long size = 0;
    char *content = node_source_read(name, &size);
    if (content == NULL) return;
    scan_content_for_export_flags(content);
}

char g_prebuilt_objects[EXPORT_MAX_PREBUILT][1536];
int g_prebuilt_objects_count;

int export_use_prebuilt(const char *unit) {
    char path[1536];
    if (!node_source_object_path(unit, path, sizeof(path))) {
        log_pushf("[exporter] FAILED: the SDK package has no precompiled object for %s; reinstall the SDK package.", unit);
        return 0;
    }
    int known = 0;
    for (int i = 0; i < g_prebuilt_objects_count; i++)
        if (strcmp(g_prebuilt_objects[i], path) == 0) known = 1;
    if (known) return 1;
    if (g_prebuilt_objects_count >= EXPORT_MAX_PREBUILT) return 0;
    snprintf(g_prebuilt_objects[g_prebuilt_objects_count++], sizeof(g_prebuilt_objects[0]), "%s", path);
    long size = 0;
    char *info = node_source_read_object_file("package.txt", &size);
    if (info == NULL) return 0;
    char key[96];
    snprintf(key, sizeof(key), "|%s|", unit);
    char *save = NULL;
    for (char *line = strtok_r(info, "\n", &save); line != NULL; line = strtok_r(NULL, "\n", &save)) {
        size_t length = strlen(line);
        while (length > 0 && line[length - 1] == '\r') line[--length] = '\0';
        char *mark = strstr(line, key);
        if (mark == NULL || mark - line > 6) continue;
        if (strncmp(line, "libs", 4) == 0) add_unique_flag(g_extra_libs, &g_extra_libs_count, mark + strlen(key));
        else if (strncmp(line, "incs", 4) == 0) add_unique_flag(g_extra_incs, &g_extra_incs_count, mark + strlen(key));
        else if (strncmp(line, "needs", 5) == 0) {
            if (strcmp(mark + strlen(key), "image_loader") == 0) g_needs_image_loader = 1;
            else if (strcmp(mark + strlen(key), "engine_context") == 0) g_needs_engine_context_stub = 1;
            else if (!export_use_prebuilt(mark + strlen(key))) { free(info); return 0; }
        }
    }
    free(info);
    return 1;
}

static int type_is_used(const char *type_name) {
    for (int t = 0; t < g_used_types_count; t++)
        if (strcmp(g_used_types[t], type_name) == 0) return 1;
    return 0;
}

static void copy_header_dependencies(const char *name, const char *dest_src_dir, int depth) {
    long size = 0;
    if (depth > 4) return;
    char *text = node_source_read(name, &size);
    if (text == NULL) return;
    for (char *line = text; line != NULL && *line != '\0'; ) {
        char *next = strchr(line, '\n');
        char *at = strstr(line, "#include");
        if (at != NULL && (next == NULL || at < next)) {
            char *open = strchr(at, '"');
            if (open != NULL && (next == NULL || open < next)) {
                char *close = strchr(open + 1, '"');
                if (close != NULL && (next == NULL || close < next) && close - open < 96) {
                    char dependency[100], destination[1600];
                    snprintf(dependency, sizeof(dependency), "%.*s", (int)(close - open - 1), open + 1);
                    snprintf(destination, sizeof(destination), "%s/%s", dest_src_dir, dependency);
                    if (node_source_copy(dependency, destination)) copy_header_dependencies(dependency, dest_src_dir, depth + 1);
                }
            }
        }
        line = next != NULL ? next + 1 : NULL;
    }
    free(text);
}

static int include_node(const char *type_name, const char *base_name, const char *dest_src_dir) {
    char name_h[100], dst_h[1600], typed_h[100], typed_dst[1600];
    snprintf(name_h, sizeof(name_h), "%s.h", base_name);
    snprintf(dst_h, sizeof(dst_h), "%s/%s.h", dest_src_dir, base_name);
    if (!export_use_prebuilt(base_name)) return 0;
    node_source_copy(name_h, dst_h);
    size_t k = 0;
    for (; type_name[k] != '\0' && k < 90; k++) typed_h[k] = (char)tolower((unsigned char)type_name[k]);
    typed_h[k] = '\0';
    strcat(typed_h, ".h");
    snprintf(typed_dst, sizeof(typed_dst), "%s/%s", dest_src_dir, typed_h);
    if (!node_source_copy(typed_h, typed_dst)) {
        log_pushf("[exporter] FAILED: the SDK package is missing %s; reinstall the SDK package.", typed_h);
        return 0;
    }
    copy_header_dependencies(name_h, dest_src_dir, 0);
    copy_header_dependencies(typed_h, dest_src_dir, 0);
    scan_node_source_for_export_flags(typed_h);
    scan_node_source_for_export_flags(name_h);
    log_pushf("[exporter] included node type: %s (%s)", type_name, base_name);
    return 1;
}

static int include_package_nodes(const char *dest_src_dir, int *matched) {
    long size = 0;
    char *info = node_source_read_object_file("package.txt", &size);
    if (info == NULL) {
        log_push("[exporter] FAILED: the SDK package has no precompiled runtime; reinstall the SDK package.");
        return 0;
    }
    int ok = 1;
    char *save = NULL;
    for (char *line = strtok_r(info, "\n", &save); line != NULL && ok; line = strtok_r(NULL, "\n", &save)) {
        char type_name[64], unit[64];
        if (sscanf(line, "node|%63[^|]|%63s", type_name, unit) != 2) continue;
        if (!type_is_used(type_name)) continue;
        if (include_node(type_name, unit, dest_src_dir)) (*matched)++;
        else ok = 0;
    }
    free(info);
    return ok;
}

static int write_dispatch_unit(const char *dest_src_dir, const char *file, const char *config_header, const char *dispatch_header) {
    char path[1700];
    snprintf(path, sizeof(path), "%s/%s", dest_src_dir, file);
    FILE *out = fopen(path, "w");
    if (out == NULL) return 0;
    fprintf(out, "#include \"%s\"\n#include \"%s\"\n", config_header, dispatch_header);
    fclose(out);
    return 1;
}

int export_nodes_copy_matched(const char *dest_src_dir) {
    int matched_count = 0;
    if (!include_package_nodes(dest_src_dir, &matched_count)) return 0;

    { char dst[1600]; snprintf(dst,sizeof(dst),"%s/node_interface.h",dest_src_dir); if(!node_source_copy("node_interface.h",dst)) return 0; }
    scan_node_source_for_export_flags("node_interface.h");

    {
        static const char *REBAX_API_FILES[] = { "rebax.h", "rebax.hpp" };
        if (!export_use_prebuilt("rebax")) return 0;
        for (size_t i = 0; i < sizeof(REBAX_API_FILES) / sizeof(REBAX_API_FILES[0]); i++) {
            char dst[1600];
            snprintf(dst, sizeof(dst), "%s/%s", dest_src_dir, REBAX_API_FILES[i]);
            if (!node_source_copy(REBAX_API_FILES[i], dst)) {
                if (i == 1) continue;
                log_pushf("[exporter] FAILED: the SDK package is missing %s; reinstall the SDK package.", REBAX_API_FILES[i]);
                return 0;
            }
            scan_node_source_for_export_flags(REBAX_API_FILES[i]);
        }
    }

    if (node_source_is_modern()) {
        static const char *MODERN_RUNTIME_FILES[] = {
            "engine_input.h", "engine_context.h", "embedded_images.h",
            "asset_image.h", "image_decode.h", "image_decode_dispatch.h", "rebax_project_config.h"
        };
        static const char *MODERN_RUNTIME_UNITS[] = { "engine_input", "engine_context", "asset_image", "image_decode" };
        for (size_t i = 0; i < sizeof(MODERN_RUNTIME_UNITS) / sizeof(MODERN_RUNTIME_UNITS[0]); i++)
            if (!export_use_prebuilt(MODERN_RUNTIME_UNITS[i])) return 0;
        for (size_t i = 0; i < sizeof(MODERN_RUNTIME_FILES) / sizeof(MODERN_RUNTIME_FILES[0]); i++) {
            char dst[1600];
            snprintf(dst, sizeof(dst), "%s/%s", dest_src_dir, MODERN_RUNTIME_FILES[i]);
            if (!node_source_copy(MODERN_RUNTIME_FILES[i], dst)) return 0;
        }
        {
            static const struct { unsigned bit; const char *macro; const char *file; } DECODERS[] = {
                { IMAGE_DECODER_PNG, "PNG", "image_png.c" }, { IMAGE_DECODER_JPEG, "JPEG", "image_jpeg.c" },
                { IMAGE_DECODER_BMP, "BMP", "image_bmp.c" }, { IMAGE_DECODER_TGA, "TGA", "image_tga.c" },
                { IMAGE_DECODER_GIF, "GIF", "image_gif.c" }, { IMAGE_DECODER_PSD, "PSD", "image_psd.c" },
                { IMAGE_DECODER_HDR, "HDR", "image_hdr.c" }
            };
            char assets[1600], config_path[1700];
            const char *project = current_project_get_path();
            snprintf(assets, sizeof(assets), "%s/assets", project != NULL ? project : ".");
            unsigned used = image_formats_scan_decoders(assets);
            snprintf(config_path, sizeof(config_path), "%s/image_formats_config.h", dest_src_dir);
            FILE *config = fopen(config_path, "w");
            if (config == NULL) return 0;
            fputs("#ifndef REBAX_IMAGE_FORMATS_CONFIG_H\n#define REBAX_IMAGE_FORMATS_CONFIG_H\n", config);
            for (size_t d = 0; d < sizeof(DECODERS) / sizeof(DECODERS[0]); d++)
                fprintf(config, "#define REBAX_IMAGE_%s %d\n", DECODERS[d].macro, (used & DECODERS[d].bit) != 0);
            fputs("#endif\n", config);
            fclose(config);
            if (!write_dispatch_unit(dest_src_dir, "rebax_image_formats.c", "image_formats_config.h", "image_decode_dispatch.h")) return 0;
            for (size_t d = 0; d < sizeof(DECODERS) / sizeof(DECODERS[0]); d++) {
                if ((used & DECODERS[d].bit) == 0) continue;
                char unit[64];
                snprintf(unit, sizeof(unit), "%s", DECODERS[d].file);
                unit[strlen(unit) - 2] = '\0';
                if (!export_use_prebuilt(unit)) return 0;
            }
        }
    }

    if (node_source_is_ps1()) {
        static const char *PS1_RUNTIME_FILES[] = { "engine_context.h", "ps1_tim.h", "embedded_images.h" };
        if (!export_use_prebuilt("engine_context") || !export_use_prebuilt("ps1_tim")) return 0;
        for (size_t i = 0; i < sizeof(PS1_RUNTIME_FILES) / sizeof(PS1_RUNTIME_FILES[0]); i++) {
            char dst[1600];
            snprintf(dst, sizeof(dst), "%s/%s", dest_src_dir, PS1_RUNTIME_FILES[i]);
            if (!node_source_copy(PS1_RUNTIME_FILES[i], dst)) return 0;
        }
    }

    if (!node_source_is_modern() && !node_source_is_ps1()) g_needs_engine_context_stub = 1;

    if (g_needs_engine_context_stub) {
        { char dst[1600]; snprintf(dst,sizeof(dst),"%s/engine_context.h",dest_src_dir); node_source_copy("engine_context.h",dst); }

        char ectx_dst[1600];
        struct stat st;
        snprintf(ectx_dst, sizeof(ectx_dst), "%s/engine_context.h", dest_src_dir);
        if (stat(ectx_dst, &st) == 0) {
            log_pushf("[exporter] verified: engine_context.h present at %s (%ld bytes)",
                      ectx_dst, (long)st.st_size);
        } else {
            log_pushf("[exporter] WARNING: engine_context.h missing after copy attempt "
                      "(source: %s)", g_nodes_src_dir);
        }
    }

    if (g_needs_image_loader) {
        int need_png = 0, need_jpeg = 0, need_bmp = 0, need_tga = 0, need_tiff = 0;
        int need_raw = 0, need_tim2 = 0, need_tim = 0;
        int need_tim2_32 = 0, need_tim2_24 = 0, need_tim2_16 = 0, need_tim2_16s = 0;
        int need_tim2_8 = 0, need_tim2_4 = 0, need_tim2_8h = 0, need_tim2_4hl = 0, need_tim2_4hh = 0;
        for (int i = 0; i < g_image_paths_count; i++) {
            const char *p = g_image_paths[i];
            const char *dot = strrchr(p, '.');
            if (dot == NULL) continue;
            if (strcasecmp(dot, ".png") == 0) need_png = 1;
            else if (strcasecmp(dot, ".jpg") == 0 || strcasecmp(dot, ".jpeg") == 0) need_jpeg = 1;
            else if (strcasecmp(dot, ".bmp") == 0) need_bmp = 1;
            else if (strcasecmp(dot, ".tga") == 0) need_tga = 1;
            else if (strcasecmp(dot, ".tif") == 0 || strcasecmp(dot, ".tiff") == 0) need_tiff = 1;
            else if (strcasecmp(dot, ".raw") == 0) need_raw = 1;
            else if (strcasecmp(dot, ".tm2") == 0 || strcasecmp(dot, ".tim2") == 0) {
                int tim2_format = rebax_tim2_format_from_file(p);
                need_tim2 = 1;
                if (tim2_format == REBAX_TIM2_32BIT) need_tim2_32 = 1;
                else if (tim2_format == REBAX_TIM2_24BIT) need_tim2_24 = 1;
                else if (tim2_format == REBAX_TIM2_16BIT) need_tim2_16 = 1;
                else if (tim2_format == REBAX_TIM2_16S) need_tim2_16s = 1;
                else if (tim2_format == REBAX_TIM2_8BIT) need_tim2_8 = 1;
                else if (tim2_format == REBAX_TIM2_4BIT) need_tim2_4 = 1;
                else if (tim2_format == REBAX_TIM2_8H) need_tim2_8h = 1;
                else if (tim2_format == REBAX_TIM2_4HL) need_tim2_4hl = 1;
                else if (tim2_format == REBAX_TIM2_4HH) need_tim2_4hh = 1;
                else {
                    need_tim2_32 = need_tim2_24 = need_tim2_16 = need_tim2_16s = 1;
                    need_tim2_8 = need_tim2_4 = need_tim2_8h = need_tim2_4hl = need_tim2_4hh = 1;
                }
            }
            else if (strcasecmp(dot, ".tim") == 0) need_tim = 1;
        }
        {
            char config_path[1600];
            FILE *config;
            snprintf(config_path, sizeof(config_path), "%s/image_loader_config.h", dest_src_dir);
            config = fopen(config_path, "w");
            if (config == NULL) return 0;
            fprintf(config, "#ifndef REBAX_IMAGE_LOADER_CONFIG_H\n#define REBAX_IMAGE_LOADER_CONFIG_H\n"
                            "#define REBAX_IMAGE_LOADER_PNG %d\n#define REBAX_IMAGE_LOADER_JPEG %d\n"
                            "#define REBAX_IMAGE_LOADER_BMP %d\n#define REBAX_IMAGE_LOADER_TGA %d\n"
                            "#define REBAX_IMAGE_LOADER_TIFF %d\n#define REBAX_IMAGE_LOADER_RAW %d\n"
                            "#define REBAX_IMAGE_LOADER_TIM2 %d\n#define REBAX_IMAGE_LOADER_TIM %d\n"
                            "#define REBAX_IMAGE_LOADER_TIM2_32 %d\n#define REBAX_IMAGE_LOADER_TIM2_24 %d\n"
                            "#define REBAX_IMAGE_LOADER_TIM2_16 %d\n#define REBAX_IMAGE_LOADER_TIM2_16S %d\n"
                            "#define REBAX_IMAGE_LOADER_TIM2_8 %d\n#define REBAX_IMAGE_LOADER_TIM2_4 %d\n"
                            "#define REBAX_IMAGE_LOADER_TIM2_8H %d\n#define REBAX_IMAGE_LOADER_TIM2_4HL %d\n"
                            "#define REBAX_IMAGE_LOADER_TIM2_4HH %d\n"
                            "#endif\n", need_png, need_jpeg, need_bmp, need_tga, need_tiff,
                            need_raw, need_tim2, need_tim, need_tim2_32, need_tim2_24,
                            need_tim2_16, need_tim2_16s, need_tim2_8, need_tim2_4,
                            need_tim2_8h, need_tim2_4hl, need_tim2_4hh);
            fclose(config);
        }
        const char *IMAGE_LOADER_FILES[] = {
            "image_loader.h", "image_loader_internal.h", "image_loader_dispatch.h", "image_loader_common.c",
            need_png ? "image_loader_png.c" : NULL,
            need_jpeg ? "image_loader_jpeg.c" : NULL,
            need_bmp ? "image_loader_bmp.c" : NULL,
            need_tga ? "image_loader_tga.c" : NULL,
            need_tiff ? "image_loader_tiff.c" : NULL,
            need_raw ? "image_loader_raw.c" : NULL,
            need_tim2 ? "image_loader_tim2_common.c" : NULL,
            need_tim2_32 ? "image_loader_tim2_32.c" : NULL,
            need_tim2_24 ? "image_loader_tim2_24.c" : NULL,
            need_tim2_16 ? "image_loader_tim2_16.c" : NULL,
            need_tim2_16s ? "image_loader_tim2_16s.c" : NULL,
            need_tim2_8 ? "image_loader_tim2_8.c" : NULL,
            need_tim2_4 ? "image_loader_tim2_4.c" : NULL,
            need_tim2_8h ? "image_loader_tim2_8h.c" : NULL,
            need_tim2_4hl ? "image_loader_tim2_4hl.c" : NULL,
            need_tim2_4hh ? "image_loader_tim2_4hh.c" : NULL,
            need_tim2 ? "image_loader_tim2_internal.h" : NULL,
            need_tim ? "image_loader_tim.c" : NULL,
        };
        for (size_t f = 0; f < sizeof(IMAGE_LOADER_FILES) / sizeof(IMAGE_LOADER_FILES[0]); f++) {
            if (IMAGE_LOADER_FILES[f] == NULL) continue;
            const char *file = IMAGE_LOADER_FILES[f];
            size_t file_length = strlen(file);
            if (file_length > 2 && strcmp(file + file_length - 2, ".c") == 0) {
                char unit[96];
                snprintf(unit, sizeof(unit), "%.*s", (int)(file_length - 2), file);
                if (!export_use_prebuilt(unit)) return 0;
                continue;
            }
            { char dst[1600]; snprintf(dst,sizeof(dst),"%s/%s",dest_src_dir,file); if(!node_source_copy(file,dst)) return 0; }
            scan_node_source_for_export_flags(file);
        }
        if (!write_dispatch_unit(dest_src_dir, "rebax_image_loaders.c", "image_loader_config.h", "image_loader_dispatch.h")) return 0;
        log_push("[exporter] included only image loader units required by project assets.");
    }

    return matched_count == g_used_types_count;
}

int export_nodes_copy_headers(const char *dest_src_dir) {
    for (int t = 0; t < g_used_types_count; t++) {
        char name[100], dst[1600];
        size_t k = 0;
        for (; g_used_types[t][k] != '\0' && k < 90; k++) name[k] = (char)tolower((unsigned char)g_used_types[t][k]);
        name[k] = '\0';
        strcat(name, ".h");
        snprintf(dst, sizeof(dst), "%s/%s", dest_src_dir, name);
        node_source_copy(name, dst);
    }
    return 1;
}
