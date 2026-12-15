#pragma once

#include <stddef.h>
#include <stdint.h>

enum chusan_patch_status {
    CHUSAN_PATCH_PENDING,
    CHUSAN_PATCH_APPLIED,
    CHUSAN_PATCH_NOT_FOUND,
    CHUSAN_PATCH_FAILED,
};

struct chusan_code_hook;

typedef bool (*chusan_code_hook_build_fn)(
        struct chusan_code_hook *hook,
        uint8_t *target,
        uint8_t *cave,
        size_t cave_len,
        size_t *cave_used);

struct chusan_code_hook {
    const char *name;
    const uint8_t *pattern;
    const char *mask;
    size_t pattern_len;
    size_t patch_len;
    uint8_t *cave;
    size_t cave_len;
    void *ctx;
    chusan_code_hook_build_fn build_cave;

    uint8_t *target;
    enum chusan_patch_status status;
    char error[96];
};

uint8_t *chusan_patch_scan_executable(
        const uint8_t *pattern,
        const char *mask,
        size_t pattern_len);

bool chusan_patch_write_bytes(void *dst, const void *src, size_t len);
bool chusan_patch_make_executable(void *ptr, size_t len);
void chusan_patch_write_jmp(uint8_t *dst, const void *target, size_t patch_len);
bool chusan_patch_install_code_hook(struct chusan_code_hook *hook);
const char *chusan_patch_status_name(enum chusan_patch_status status);
