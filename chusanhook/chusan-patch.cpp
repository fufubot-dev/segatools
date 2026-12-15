#include "chusanhook/chusan-patch.h"

#include <windows.h>

#include <stdio.h>
#include <string.h>

#include "util/dprintf.h"

static bool chusan_patch_match(
        const uint8_t *ptr,
        const uint8_t *pattern,
        const char *mask,
        size_t pattern_len)
{
    for (size_t i = 0; i < pattern_len; i++) {
        if (mask != NULL && mask[i] == '?') {
            continue;
        }

        if (ptr[i] != pattern[i]) {
            return false;
        }
    }

    return true;
}

uint8_t *chusan_patch_scan_executable(
        const uint8_t *pattern,
        const char *mask,
        size_t pattern_len)
{
    SYSTEM_INFO sys_info;
    MEMORY_BASIC_INFORMATION mbi;
    uintptr_t address;
    uintptr_t max_address;

    GetSystemInfo(&sys_info);

    address = (uintptr_t) sys_info.lpMinimumApplicationAddress;
    max_address = (uintptr_t) sys_info.lpMaximumApplicationAddress;

    while (address < max_address) {
        if (VirtualQuery((void *) address, &mbi, sizeof(mbi)) == 0) {
            address += 0x1000;
            continue;
        }

        if (mbi.State == MEM_COMMIT
                && (mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ |
                    PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0
                && (mbi.Protect & PAGE_GUARD) == 0
                && mbi.RegionSize >= pattern_len) {
            uint8_t *begin;
            uint8_t *end;

            begin = (uint8_t *) mbi.BaseAddress;
            end = begin + mbi.RegionSize - pattern_len;

            for (uint8_t *ptr = begin; ptr <= end; ptr++) {
                if (chusan_patch_match(ptr, pattern, mask, pattern_len)) {
                    return ptr;
                }
            }
        }

        address = (uintptr_t) mbi.BaseAddress + mbi.RegionSize;
    }

    return NULL;
}

bool chusan_patch_write_bytes(void *dst, const void *src, size_t len)
{
    DWORD old_protect;
    DWORD ignored;

    if (!VirtualProtect(dst, len, PAGE_EXECUTE_READWRITE, &old_protect)) {
        return false;
    }

    memcpy(dst, src, len);
    FlushInstructionCache(GetCurrentProcess(), dst, len);
    VirtualProtect(dst, len, old_protect, &ignored);

    return true;
}

bool chusan_patch_make_executable(void *ptr, size_t len)
{
    DWORD old_protect;

    if (!VirtualProtect(ptr, len, PAGE_EXECUTE_READWRITE, &old_protect)) {
        return false;
    }

    FlushInstructionCache(GetCurrentProcess(), ptr, len);

    return true;
}

void chusan_patch_write_jmp(uint8_t *dst, const void *target, size_t patch_len)
{
    dst[0] = 0xe9;
    *(int32_t *) &dst[1] = (int32_t) ((uintptr_t) target - ((uintptr_t) dst + 5));

    for (size_t i = 5; i < patch_len; i++) {
        dst[i] = 0x90;
    }
}

bool chusan_patch_install_code_hook(struct chusan_code_hook *hook)
{
    uint8_t patch[32];
    size_t cave_used;

    if (hook == NULL
            || hook->name == NULL
            || hook->pattern == NULL
            || hook->pattern_len == 0
            || hook->patch_len < 5
            || hook->patch_len > sizeof(patch)
            || hook->cave == NULL
            || hook->cave_len == 0
            || hook->build_cave == NULL) {
        return false;
    }

    hook->target = chusan_patch_scan_executable(
            hook->pattern,
            hook->mask,
            hook->pattern_len);

    if (hook->target == NULL) {
        hook->status = CHUSAN_PATCH_NOT_FOUND;
        snprintf(hook->error, sizeof(hook->error), "pattern not found");
        dprintf("Chusan patch: %s pattern not found\n", hook->name);
        return false;
    }

    memset(hook->cave, 0xcc, hook->cave_len);
    cave_used = 0;

    if (!hook->build_cave(
            hook,
            hook->target,
            hook->cave,
            hook->cave_len,
            &cave_used)) {
        hook->status = CHUSAN_PATCH_FAILED;
        dprintf("Chusan patch: %s cave build failed: %s\n",
                hook->name,
                hook->error);
        return false;
    }

    if (cave_used == 0 || cave_used > hook->cave_len) {
        hook->status = CHUSAN_PATCH_FAILED;
        snprintf(hook->error, sizeof(hook->error), "invalid cave size");
        return false;
    }

    if (!chusan_patch_make_executable(hook->cave, hook->cave_len)) {
        hook->status = CHUSAN_PATCH_FAILED;
        snprintf(hook->error, sizeof(hook->error), "cave protect failed");
        return false;
    }

    chusan_patch_write_jmp(patch, hook->cave, hook->patch_len);

    if (!chusan_patch_write_bytes(hook->target, patch, hook->patch_len)) {
        hook->status = CHUSAN_PATCH_FAILED;
        snprintf(hook->error, sizeof(hook->error), "target patch failed");
        return false;
    }

    hook->status = CHUSAN_PATCH_APPLIED;
    hook->error[0] = '\0';
    dprintf("Chusan patch: %s installed at %p\n", hook->name, hook->target);

    return true;
}

const char *chusan_patch_status_name(enum chusan_patch_status status)
{
    switch (status) {
    case CHUSAN_PATCH_PENDING:
        return "Pending";

    case CHUSAN_PATCH_APPLIED:
        return "Applied";

    case CHUSAN_PATCH_NOT_FOUND:
        return "Not found";

    case CHUSAN_PATCH_FAILED:
        return "Failed";

    default:
        return "Unknown";
    }
}
