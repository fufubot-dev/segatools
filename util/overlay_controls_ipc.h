#pragma once

#include <windows.h>

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Generic plugin-declared overlay controls channel.
 *
 * A runtime plugin publishes:
 * - api_version / provider / title
 * - current control items and their values
 * - optional status text
 *
 * The overlay renders the published controls as-is and sends commands back
 * through command_id / command_value by incrementing command_seq.
 */

#define OVERLAY_CONTROLS_API_VERSION 1
#define OVERLAY_CONTROLS_IPC_ABI_TAG "abi3"
#define OVERLAY_CONTROLS_MAX_ITEMS 1024
#define OVERLAY_CONTROLS_PROVIDER_LEN 32
#define OVERLAY_CONTROLS_TITLE_LEN 48
#define OVERLAY_CONTROLS_GROUP_LEN 48
#define OVERLAY_CONTROLS_LABEL_LEN 48
#define OVERLAY_CONTROLS_HELP_LEN 96
#define OVERLAY_CONTROLS_TEXT_LEN 160
#define OVERLAY_CONTROLS_STATUS_LEN 160

enum overlay_control_kind {
    OVERLAY_CONTROL_KIND_NONE = 0,
    OVERLAY_CONTROL_KIND_BUTTON = 1,
    OVERLAY_CONTROL_KIND_TOGGLE = 2,
    OVERLAY_CONTROL_KIND_SLIDER = 3,
    OVERLAY_CONTROL_KIND_TEXT = 4,
    OVERLAY_CONTROL_KIND_RADIO = 5,
};

enum overlay_control_flags {
    OVERLAY_CONTROL_FLAG_NONE = 0,
    OVERLAY_CONTROL_FLAG_HEX = 0x0001,
    OVERLAY_CONTROL_FLAG_READ_ONLY = 0x0002,
};

struct overlay_control_item {
    volatile LONG id;
    volatile LONG kind;
    volatile LONG value;
    volatile LONG min_value;
    volatile LONG max_value;
    volatile LONG step_value;
    volatile LONG flags;
    char group[OVERLAY_CONTROLS_GROUP_LEN];
    char label[OVERLAY_CONTROLS_LABEL_LEN];
    char help[OVERLAY_CONTROLS_HELP_LEN];
    char text[OVERLAY_CONTROLS_TEXT_LEN];
};

struct overlay_controls_ipc_shared {
    volatile LONG api_version;
    volatile LONG publish_seq;
    volatile LONG item_count;
    char provider[OVERLAY_CONTROLS_PROVIDER_LEN];
    char title[OVERLAY_CONTROLS_TITLE_LEN];
    struct overlay_control_item items[OVERLAY_CONTROLS_MAX_ITEMS];

    volatile LONG command_seq;
    volatile LONG command_ack;
    volatile LONG command_id;
    volatile LONG command_value;
    char command_text[OVERLAY_CONTROLS_TEXT_LEN];

    char status[OVERLAY_CONTROLS_STATUS_LEN];
};

static inline uint32_t overlay_controls_ipc_hash_path(const char *path)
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

static inline uint32_t overlay_controls_ipc_hash_wpath(const wchar_t *path)
{
    uint32_t hash;

    hash = 2166136261u;

    if (path == NULL) {
        return hash;
    }

    while (*path != L'\0') {
        wchar_t ch;
        char utf8[8];
        int len;

        ch = *path++;

        if (ch == L'\\') {
            ch = L'/';
        }

        ch = towlower(ch);
        len = WideCharToMultiByte(
                CP_UTF8,
                0,
                &ch,
                1,
                utf8,
                sizeof(utf8),
                NULL,
                NULL);

        if (len <= 0) {
            continue;
        }

        for (int i = 0; i < len; i++) {
            hash ^= (unsigned char) utf8[i];
            hash *= 16777619u;
        }
    }

    return hash;
}

static inline void overlay_controls_ipc_format_name(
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
            "Local\\segatools_overlay_controls_%08x_%s",
            (unsigned int) overlay_controls_ipc_hash_path(path),
            OVERLAY_CONTROLS_IPC_ABI_TAG);
    out[count - 1] = '\0';
}

static inline void overlay_controls_ipc_format_name_w(
        char *out,
        size_t count,
        const wchar_t *path)
{
    if (out == NULL || count == 0) {
        return;
    }

    snprintf(
            out,
            count,
            "Local\\segatools_overlay_controls_%08x_%s",
            (unsigned int) overlay_controls_ipc_hash_wpath(path),
            OVERLAY_CONTROLS_IPC_ABI_TAG);
    out[count - 1] = '\0';
}

#ifdef __cplusplus
}
#endif
