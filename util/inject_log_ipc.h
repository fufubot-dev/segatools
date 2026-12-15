#pragma once

#include <windows.h>

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define INJECT_LOG_IPC_MAX_LINES 128
#define INJECT_LOG_IPC_LINE_LEN 256

struct inject_log_ipc_entry {
    volatile LONG seq;
    char text[INJECT_LOG_IPC_LINE_LEN];
};

struct inject_log_ipc_shared {
    volatile LONG next_seq;
    struct inject_log_ipc_entry entries[INJECT_LOG_IPC_MAX_LINES];
};

static inline uint32_t inject_log_ipc_hash_path(const char *path)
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

static inline void inject_log_ipc_format_name(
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
            "Local\\segatools_inject_log_%08x",
            (unsigned int) inject_log_ipc_hash_path(path));
    out[count - 1] = '\0';
}

#ifdef __cplusplus
}
#endif
