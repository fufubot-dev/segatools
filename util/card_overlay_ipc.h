#pragma once

#include <windows.h>

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "util/overlay_controls_ipc.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CARD_OVERLAY_TEXT_LEN 160
#define CARD_OVERLAY_IPC_ABI_TAG "abi2"
#define CARD_OVERLAY_CAP_COMMANDS 0x0001

#define CARD_OVERLAY_ACTION_SCAN_AIME_FILE 0x0001
#define CARD_OVERLAY_ACTION_SCAN_FELICA_FILE 0x0002
#define CARD_OVERLAY_ACTION_SCAN_MIFARE_FILE 0x0004
#define CARD_OVERLAY_ACTION_SCAN_AUTO 0x0008
#define CARD_OVERLAY_ACTION_SCAN_MANUAL_AIME 0x0010
#define CARD_OVERLAY_ACTION_SCAN_MANUAL_FELICA 0x0020
#define CARD_OVERLAY_ACTION_SCAN_MANUAL_MIFARE 0x0040
#define CARD_OVERLAY_ACTION_RANDOM_FELICA 0x0080
#define CARD_OVERLAY_ACTION_CLEAR 0x0100

#define CARD_OVERLAY_READER_INPUT_FLAG_HEX 0x0001

enum card_overlay_card_type {
    CARD_OVERLAY_CARD_NONE = 0,
    CARD_OVERLAY_CARD_AIME = 1,
    CARD_OVERLAY_CARD_FELICA = 2,
    CARD_OVERLAY_CARD_MIFARE = 3,
};

enum card_overlay_source_type {
    CARD_OVERLAY_SOURCE_NONE = 0,
    CARD_OVERLAY_SOURCE_FILE = 1,
    CARD_OVERLAY_SOURCE_REMOTE = 2,
    CARD_OVERLAY_SOURCE_MANUAL = 3,
    CARD_OVERLAY_SOURCE_GENERATED = 4,
    CARD_OVERLAY_SOURCE_IO = 5,
};

enum card_overlay_command_type {
    CARD_OVERLAY_CMD_NONE = 0,
    CARD_OVERLAY_CMD_SCAN_AIME_FILE = 1,
    CARD_OVERLAY_CMD_SCAN_FELICA_FILE = 2,
    CARD_OVERLAY_CMD_SCAN_MIFARE_FILE = 3,
    CARD_OVERLAY_CMD_SCAN_AUTO = 4,
    CARD_OVERLAY_CMD_SCAN_MANUAL_AIME = 5,
    CARD_OVERLAY_CMD_SCAN_MANUAL_FELICA = 6,
    CARD_OVERLAY_CMD_SCAN_MANUAL_MIFARE = 7,
    CARD_OVERLAY_CMD_RANDOM_FELICA = 8,
    CARD_OVERLAY_CMD_CLEAR = 9,
};

struct card_overlay_ipc_shared {
    volatile LONG command_seq;
    volatile LONG command_ack;
    volatile LONG command_type;
    char command_text[CARD_OVERLAY_TEXT_LEN];

    volatile LONG status_seq;
    volatile LONG capabilities;
    volatile LONG actions;
    volatile LONG active_type;
    volatile LONG active_source;
    volatile LONG active_present;
    DWORD active_until;
    char active_primary[CARD_OVERLAY_TEXT_LEN];
    char active_secondary[CARD_OVERLAY_TEXT_LEN];
    char message[CARD_OVERLAY_TEXT_LEN];

    char aime_path[MAX_PATH];
    char mifare_path[MAX_PATH];
    char felica_path[MAX_PATH];
    char aime_file[CARD_OVERLAY_TEXT_LEN];
    char mifare_file[CARD_OVERLAY_TEXT_LEN];
    char felica_file[CARD_OVERLAY_TEXT_LEN];

    volatile LONG vfd_status_seq;
    volatile LONG aime_extra_status_seq;
    volatile LONG aime_radio_on;
    volatile LONG aime_update_mode;
    volatile LONG aime_hex_status;
    uint8_t vfd_encoding;
    uint8_t vfd_text_speed;
    uint8_t vfd_scroll_enabled;
    uint8_t vfd_rotate;
    uint8_t vfd_brightness;
    uint8_t vfd_screen_on;
    uint16_t vfd_h_scroll;
    uint16_t vfd_cursor_x;
    uint8_t vfd_cursor_y;
    uint16_t vfd_wnd_x0;
    uint8_t vfd_wnd_y0;
    uint16_t vfd_wnd_x1;
    uint8_t vfd_wnd_y1;
    uint32_t vfd_clear_seq;
    char vfd_text[CARD_OVERLAY_TEXT_LEN];
    char aime_last_hex[CARD_OVERLAY_TEXT_LEN];

    volatile LONG reader_control_publish_seq;
    volatile LONG reader_control_item_count;
    char reader_control_title[OVERLAY_CONTROLS_TITLE_LEN];
    struct overlay_control_item reader_controls[OVERLAY_CONTROLS_MAX_ITEMS];
    volatile LONG reader_control_command_seq;
    volatile LONG reader_control_command_ack;
    volatile LONG reader_control_command_id;
    volatile LONG reader_control_command_value;
    char reader_control_command_text[CARD_OVERLAY_TEXT_LEN];
    volatile LONG reader_control_input_flags;
    char reader_control_input_label[OVERLAY_CONTROLS_TITLE_LEN];
    char reader_control_input_help[OVERLAY_CONTROLS_STATUS_LEN];
    char reader_control_status[OVERLAY_CONTROLS_STATUS_LEN];
    char felica_idm[CARD_OVERLAY_TEXT_LEN];
    char felica_pmm[CARD_OVERLAY_TEXT_LEN];
    char felica_minime_access_code[CARD_OVERLAY_TEXT_LEN];
    char felica_real_access_code[CARD_OVERLAY_TEXT_LEN];
};

static inline uint32_t card_overlay_ipc_hash_path(const char *path)
{
    uint32_t hash;
    unsigned char ch;

    hash = 2166136261u;

    if (path == NULL) {
        return hash;
    }

    while (*path != '\0') {
        ch = (unsigned char) *path++;

        if (ch == '\\') {
            ch = '/';
        }

        ch = (unsigned char) tolower(ch);
        hash ^= ch;
        hash *= 16777619u;
    }

    return hash;
}

static inline void card_overlay_ipc_format_name(
        char *out,
        size_t count,
        const char *path)
{
    if (out == NULL || count == 0) {
        return;
    }

    snprintf(
            out,
            count,
            "Local\\segatools_card_overlay_%08x_%s",
            (unsigned int) card_overlay_ipc_hash_path(path),
            CARD_OVERLAY_IPC_ABI_TAG);
    out[count - 1] = '\0';
}

#ifdef __cplusplus
}
#endif
