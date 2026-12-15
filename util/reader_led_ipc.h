#pragma once

#include <windows.h>

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define READER_LED_IPC_API_VERSION 1

struct reader_led_ipc_shared {
    volatile LONG api_version;
    volatile LONG status_seq;
    uint8_t rgb[3];
    uint8_t reserved;
};

static inline uint32_t reader_led_ipc_hash_path(const char *path)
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

static inline void reader_led_ipc_format_name(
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
            "Local\\segatools_reader_led_%08x",
            (unsigned int) reader_led_ipc_hash_path(path));
    out[count - 1] = '\0';
}

#ifdef __cplusplus
}
#endif
