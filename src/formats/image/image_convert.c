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
#include <sys/stat.h>

#include "filesystem/rebax_fs.h"
#include "formats/image/image_convert.h"
#include "formats/image_loader.h"
#include "formats/image_ops.h"
#include "formats/image_writer.h"

static const char *const NAMES[IMAGE_TARGET_COUNT] = { "PNG", "JPG", "BMP", "TGA", "GIF", "TIFF", "WebP", "PSD", "HDR", "TIM", "TM2" };
static const char *const EXTENSIONS[IMAGE_TARGET_COUNT] = { "png", "jpg", "bmp", "tga", "gif", "tif", "webp", "psd", "hdr", "tim", "tm2" };

const char *image_convert_target_name(int target) {
    return target >= 0 && target < IMAGE_TARGET_COUNT ? NAMES[target] : "";
}

const char *image_convert_target_extension(int target) {
    return target >= 0 && target < IMAGE_TARGET_COUNT ? EXTENSIONS[target] : "";
}

static const char *extension_of(const char *path) {
    const char *dot = path != NULL ? strrchr(path, '.') : NULL;
    return dot != NULL ? dot + 1 : "";
}

int image_convert_target_of(const char *path) {
    const char *ext = extension_of(path);
    if (strcasecmp(ext, "jpeg") == 0) ext = "jpg";
    else if (strcasecmp(ext, "tiff") == 0) ext = "tif";
    else if (strcasecmp(ext, "tim2") == 0) ext = "tm2";
    for (int i = 0; i < IMAGE_TARGET_COUNT; i++)
        if (strcasecmp(ext, EXTENSIONS[i]) == 0) return i;
    return -1;
}

int image_convert_has_quality(int target) {
    return target == IMAGE_TARGET_JPG || target == IMAGE_TARGET_WEBP;
}

int image_convert_has_depth(int target) {
    return target == IMAGE_TARGET_TIM || target == IMAGE_TARGET_TM2;
}

void image_convert_options_default(int target, image_convert_options_t *options) {
    options->percent = 100;
    options->quality = 90;
    options->depth = image_convert_has_depth(target) ? 8 : 32;
}

static void report_add(image_report_t *report, const char *text) {
    if (report == NULL || report->count >= IMAGE_REPORT_LINES) return;
    snprintf(report->lines[report->count++], IMAGE_REPORT_WIDTH, "%s", text);
}

static long file_size_of(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 ? (long)st.st_size : 0;
}

static int gif_frame_count(const char *path) {
    FILE *f = fopen(path, "rb");
    unsigned char head[13];
    int frames = 0, c;
    if (f == NULL) return 0;
    if (fread(head, 1, 13, f) != 13) { fclose(f); return 0; }
    if (head[10] & 0x80) fseek(f, 3L << ((head[10] & 7) + 1), SEEK_CUR);
    while ((c = fgetc(f)) != EOF) {
        if (c == 0x3B) break;
        if (c == 0x2C) {
            unsigned char d[9];
            int flags, size;
            if (fread(d, 1, 9, f) != 9) break;
            flags = d[8];
            if (flags & 0x80) fseek(f, 3L << ((flags & 7) + 1), SEEK_CUR);
            if (fgetc(f) == EOF) break;
            frames++;
            while ((size = fgetc(f)) > 0) fseek(f, size, SEEK_CUR);
        } else if (c == 0x21) {
            int size;
            if (fgetc(f) == EOF) break;
            while ((size = fgetc(f)) > 0) fseek(f, size, SEEK_CUR);
        } else {
            break;
        }
    }
    fclose(f);
    return frames;
}

void image_convert_info(const char *path, image_info_t *info) {
    int w = 0, h = 0;
    unsigned char *px;
    const char *ext = extension_of(path);
    memset(info, 0, sizeof(*info));
    snprintf(info->format, sizeof(info->format), "%s", ext);
    for (char *p = info->format; *p; p++) if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 32);
    info->file_size = file_size_of(path);
    px = image_loader_editor_load(path, &w, &h, 0, 0, 0);
    if (px == NULL) return;
    info->ok = 1;
    info->width = w;
    info->height = h;
    for (size_t i = 0; i < (size_t)w * (size_t)h; i++)
        if (px[i * 4 + 3] != 255) { info->has_alpha = 1; break; }
    info->colors = image_ops_count_colors(px, w, h, 257);
    info->frames = strcasecmp(ext, "gif") == 0 ? gif_frame_count(path) : 1;
    free(px);
}

static int make_output_path(const char *source, const char *ext, char *out, int out_size) {
    char base[1024];
    const char *dot = strrchr(source, '.');
    int length = dot != NULL ? (int)(dot - source) : (int)strlen(source);
    if (length <= 0 || length >= (int)sizeof(base)) return 0;
    memcpy(base, source, (size_t)length);
    base[length] = '\0';
    snprintf(out, (size_t)out_size, "%s.%s", base, ext);
    for (int i = 2; rebax_fs_exists(out) && i < 1000; i++) snprintf(out, (size_t)out_size, "%s_%d.%s", base, i, ext);
    return !rebax_fs_exists(out);
}

int image_convert_run(const char *source, int target, const image_convert_options_t *options, char *out_path, int out_size, image_report_t *report) {
    image_info_t info;
    image_convert_options_t o;
    unsigned char *px, *resized = NULL;
    int w = 0, h = 0, ok;
    char line[IMAGE_REPORT_WIDTH];
    if (report != NULL) report->count = 0;
    if (target < 0 || target >= IMAGE_TARGET_COUNT) return 0;
    o = *options;
    if (o.percent < 1) o.percent = 1;
    if (o.percent > 800) o.percent = 800;
    image_convert_info(source, &info);
    px = image_loader_editor_load(source, &w, &h, 0, 0, 0);
    if (px == NULL) return 0;
    if (o.percent != 100) {
        long nw = ((long)w * o.percent + 50) / 100, nh = ((long)h * o.percent + 50) / 100;
        if (nw < 1) nw = 1;
        if (nh < 1) nh = 1;
        resized = image_ops_resize(px, w, h, (int)nw, (int)nh, 1);
        if (resized == NULL) { free(px); report_add(report, "The picture is too large to resize."); return 0; }
        free(px);
        px = resized;
        w = (int)nw;
        h = (int)nh;
        snprintf(line, sizeof(line), "Size changed to %d x %d.", w, h);
        report_add(report, line);
    }
    if (!make_output_path(source, EXTENSIONS[target], out_path, out_size)) { free(px); return 0; }
    ok = image_writer_write(out_path, px, w, h, o.depth, o.quality);
    free(px);
    if (!ok) {
        remove(out_path);
        return 0;
    }
    if (target == IMAGE_TARGET_TIM) {
        int align = o.depth == 4 ? 4 : (o.depth == 16 ? 1 : 2), padded = (w + align - 1) / align * align;
        if (padded != w) {
            snprintf(line, sizeof(line), "The width was adjusted to %d pixels for this format.", padded);
            report_add(report, line);
        }
    }
    if (info.has_alpha && (target == IMAGE_TARGET_JPG || target == IMAGE_TARGET_BMP))
        report_add(report, "Transparent areas were filled with white.");
    if (info.has_alpha && target == IMAGE_TARGET_GIF) report_add(report, "Transparency is on or off only (no soft edges).");
    if (info.has_alpha && image_convert_has_depth(target) && o.depth != 16 && !(target == IMAGE_TARGET_TM2 && o.depth == 32))
        report_add(report, "Transparency is not kept with this choice.");
    if (target == IMAGE_TARGET_GIF && info.colors > 256) report_add(report, "Colors were reduced to 256.");
    if (image_convert_has_depth(target) && o.depth == 4 && info.colors > 16) report_add(report, "Colors were reduced to 16.");
    if (image_convert_has_depth(target) && o.depth == 8 && info.colors > 256) report_add(report, "Colors were reduced to 256.");
    if (image_convert_has_depth(target) && o.depth == 16 && info.colors > 256) report_add(report, "Colors were reduced to thousands of colors.");
    if (image_convert_has_quality(target) && o.quality < 100) report_add(report, "Some fine detail was lost to make the file smaller.");
    if (target == IMAGE_TARGET_HDR) report_add(report, "The picture keeps its normal brightness range.");
    if (target == IMAGE_TARGET_PSD) report_add(report, "Saved as a single flat layer.");
    if (info.frames > 1) report_add(report, "Only the first frame of the animation was converted.");
    return 1;
}
