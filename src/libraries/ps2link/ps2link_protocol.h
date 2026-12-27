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

#ifndef PS2LINK_PROTOCOL_H
#define PS2LINK_PROTOCOL_H

static inline void ps2link_put32(unsigned char *p, unsigned int v) {
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static inline unsigned int ps2link_get32(const unsigned char *p) {
    return ((unsigned int)p[0] << 24) | ((unsigned int)p[1] << 16) | ((unsigned int)p[2] << 8) | (unsigned int)p[3];
}

#define PS2LINK_PORT_REQUEST 0x4711
#define PS2LINK_PORT_COMMAND 0x4712
#define PS2LINK_PORT_CONSOLE 0x4712

#define PS2LINK_HEADER_SIZE 6
#define PS2LINK_PATH_SIZE 256
#define PS2LINK_MAX_REQUEST_PAYLOAD 512

#define PS2LINK_COMMAND_RESET 0xBABE0201u
#define PS2LINK_COMMAND_EXECIOP 0xBABE0202u
#define PS2LINK_COMMAND_EXECEE 0xBABE0203u
#define PS2LINK_COMMAND_DUMPREG 0xBABE020Au

#define PS2LINK_REQUEST_OPEN 0xBABE0111u
#define PS2LINK_REQUEST_CLOSE 0xBABE0121u
#define PS2LINK_REQUEST_READ 0xBABE0131u
#define PS2LINK_REQUEST_WRITE 0xBABE0141u
#define PS2LINK_REQUEST_LSEEK 0xBABE0151u
#define PS2LINK_REQUEST_OPENDIR 0xBABE0161u
#define PS2LINK_REQUEST_CLOSEDIR 0xBABE0171u
#define PS2LINK_REQUEST_READDIR 0xBABE0181u
#define PS2LINK_REQUEST_REMOVE 0xBABE0191u
#define PS2LINK_REQUEST_MKDIR 0xBABE01A1u
#define PS2LINK_REQUEST_RMDIR 0xBABE01B1u
#define PS2LINK_REQUEST_GETSTAT 0xBABE01C1u

#define PS2LINK_RESPONSE_OPEN 0xBABE0112u
#define PS2LINK_RESPONSE_CLOSE 0xBABE0122u
#define PS2LINK_RESPONSE_READ 0xBABE0132u
#define PS2LINK_RESPONSE_WRITE 0xBABE0142u
#define PS2LINK_RESPONSE_LSEEK 0xBABE0152u
#define PS2LINK_RESPONSE_OPENDIR 0xBABE0162u
#define PS2LINK_RESPONSE_CLOSEDIR 0xBABE0172u
#define PS2LINK_RESPONSE_READDIR 0xBABE0182u
#define PS2LINK_RESPONSE_REMOVE 0xBABE0192u
#define PS2LINK_RESPONSE_MKDIR 0xBABE01A2u
#define PS2LINK_RESPONSE_RMDIR 0xBABE01B2u
#define PS2LINK_RESPONSE_GETSTAT 0xBABE01C2u

#define PS2LINK_OPEN_READ 0x0001
#define PS2LINK_OPEN_WRITE 0x0002
#define PS2LINK_OPEN_APPEND 0x0100
#define PS2LINK_OPEN_CREATE 0x0200
#define PS2LINK_OPEN_TRUNCATE 0x0400

#define PS2LINK_MODE_FILE 0x10
#define PS2LINK_MODE_DIRECTORY 0x20

#define PS2LINK_PING_PATH "rebax.ping"
#define PS2LINK_PING_REGISTERS 1

#endif
