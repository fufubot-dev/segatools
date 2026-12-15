#pragma once

#include <windows.h>

#include <stdbool.h>

#define EWF_MAX_VIRTUAL_FILES 255
#define EWF_DEFAULT_FILE_BUFFER_SIZE 1024

struct ewf_config {
    bool enable;
    bool full;
};

struct ewf_virtual_file {
    HANDLE virtual_handle;
    wchar_t path[MAX_PATH];
    size_t length;
    size_t alloc_length;
    void *data;
};

struct ewf_real_handle {
    HANDLE real_handle;
    struct ewf_virtual_file *virtual_file;
    size_t offset;
};

HRESULT ewf_hook_init(const struct ewf_config *config);
