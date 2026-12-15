#pragma once

#include "board/vfd-frame.h"

enum {
    VFD_CMD_WRITE_STATIC = 0x00,
    VFD_CMD_GET_VERSION = 0x5B,
    VFD_CMD_RESET = 0x0B,
    VFD_CMD_CLEAR_SCREEN = 0x0C,
    VFD_CMD_SET_BRIGHTNESS = 0x20,
    VFD_CMD_SET_SCREEN_ON = 0x21,
    VFD_CMD_SET_H_SCROLL = 0x22,
    VFD_CMD_DRAW_IMAGE = 0x2E,
    VFD_CMD_SET_CURSOR = 0x30,
    VFD_CMD_SET_ENCODING = 0x32,
    VFD_CMD_SET_TEXT_WND = 0x40,
    VFD_CMD_SET_TEXT_SPEED = 0x41,
    VFD_CMD_WRITE_TEXT = 0x50,
    VFD_CMD_ENABLE_SCROLL = 0x51,
    VFD_CMD_DISABLE_SCROLL = 0x52,
    VFD_CMD_ROTATE = 0x5D,
    VFD_CMD_CREATE_CHAR = 0xA3,
    VFD_CMD_CREATE_CHAR2 = 0xA4,
};

struct vfd_resp_board_info {
    uint8_t unk1;
    char version[5];
    uint8_t unk2;
};
