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
#include "exporters/common/export_internal.h"
#include "exporters/common/node_source.h"

static const char *ENGINE_CONTEXT_IMPL_SOURCE =
        "#include <stddef.h>\n"
    "#include <gsKit.h>\n"
    "#include <dmaKit.h>\n"
    "#include \"engine_context.h\"\n"
    "\n"
    "static GSGLOBAL *g_gs_global = NULL;\n"
    "static int g_initialized = 0;\n"
    "\n"
    "GSGLOBAL *engine_get_gs_global(void) {\n"
    "    if (g_initialized) return g_gs_global;\n"
    "    g_initialized = 1;\n"
    "\n"
    "    g_gs_global = gsKit_init_global();\n"
    "    g_gs_global->PSM = GS_PSM_CT24;\n"
    "    g_gs_global->PSMZ = GS_PSMZ_16S;\n"
    "\n"
    "    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC,\n"
    "                D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);\n"
    "    dmaKit_chan_init(DMA_CHANNEL_GIF);\n"
    "\n"
    "    gsKit_init_screen(g_gs_global);\n"
    "    gsKit_mode_switch(g_gs_global, GS_PERSISTENT);\n"
    "\n"
    "    return g_gs_global;\n"
    "}\n";

void export_codegen_write_engine_context_impl(const char *src_dir) {
    if (node_source_is_ps1()) return;
    if (node_source_is_modern()) return;
    char path[1600];
    snprintf(path, sizeof(path), "%s/engine_context_impl.c", src_dir);
    FILE *f = fopen(path, "w");
    if (f != NULL) { fputs(ENGINE_CONTEXT_IMPL_SOURCE, f); fclose(f); }
}
