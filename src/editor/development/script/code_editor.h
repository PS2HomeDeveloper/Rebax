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

#ifndef CODE_EDITOR_H
#define CODE_EDITOR_H

void code_editor_update(int x, int y, int w, int h);
void code_editor_draw(int x, int y, int w, int h);
void code_editor_set_active(int active);
int code_editor_open_path(const char *path);
void code_editor_goto(int line, int column);
int code_editor_doc_count(void);
int code_editor_doc_active(void);
const char *code_editor_doc_path(int index);
void code_editor_doc_caret(int index, int *line, int *column);
void code_editor_doc_set_caret(int index, int line, int column);
const char *code_editor_current_title(void);
int code_editor_is_dirty(void);
const char *code_editor_current_path(void);
int code_editor_has_focus(void);
int code_editor_save_current(int allow_dialog);
void code_editor_close_all(void);
void code_editor_shutdown(void);

#endif
