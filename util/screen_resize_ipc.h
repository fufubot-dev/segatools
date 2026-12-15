#pragma once

#include <windows.h>

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCREEN_RESIZE_IPC_API_VERSION 1

struct screen_resize_ipc_shared {
    volatile LONG api_version;
    volatile LONG publish_seq;

    volatile LONG command_seq;
    volatile LONG command_ack;

    volatile LONG enable;
    float scale_x;
    float scale_y;
    volatile LONG offset_x;
    volatile LONG offset_y;
    volatile LONG linear_filter;
    volatile LONG keep_aspect_ratio;
    volatile LONG reset;

    volatile LONG status_valid;
    volatile LONG backbuffer_width;
    volatile LONG backbuffer_height;
    volatile LONG display_width;
    volatile LONG display_height;
    volatile LONG content_left;
    volatile LONG content_top;
    volatile LONG content_width;
    volatile LONG content_height;
    volatile LONG auto_fit_active;
};

static inline uint32_t screen_resize_ipc_hash_path(const char *path)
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

static inline void screen_resize_ipc_format_name(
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
            "Local\\segatools_screen_resize_%08x",
            (unsigned int) screen_resize_ipc_hash_path(path));
    out[count - 1] = '\0';
}

#ifdef __cplusplus
}
#endif
