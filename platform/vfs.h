#pragma once

#include <windows.h>

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define VFS_MAX_REDIRECTIONS 8

struct vfs_path_redirection {
    wchar_t from[MAX_PATH];
    wchar_t to[MAX_PATH];
};

struct vfs_config {
    bool enable;
    bool is_alls;
    wchar_t amfs[MAX_PATH];
    wchar_t appdata[MAX_PATH];
    wchar_t option[MAX_PATH];
    struct vfs_path_redirection redirections[VFS_MAX_REDIRECTIONS];
    uint8_t dipsw;
};

HRESULT vfs_hook_init(const struct vfs_config *config, const char* game_id, const char* keychip_game_id);
