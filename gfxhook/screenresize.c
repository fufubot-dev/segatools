#include <windows.h>

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#include "gfx.h"
#include "d3d9-screenresize.h"
#include "screenresize.h"

#include "util/dprintf.h"
#include "util/screen_resize_ipc.h"

#ifndef _countof
#define _countof(x) (sizeof(x) / sizeof((x)[0]))
#endif

struct gfx_screen_resize_ipc_state {
    HANDLE mapping;
    struct screen_resize_ipc_shared *shared;
    LONG last_command_seq;
    bool initialized;
};

static struct gfx_screen_resize_ipc_state gfx_screen_resize_ipc;

static void gfx_screen_resize_ipc_get_key_path(char *path, size_t count)
{
    DWORD result;

    if (path == NULL || count == 0) {
        return;
    }

    result = GetCurrentDirectoryA((DWORD) count, path);

    if (result == 0 || result >= count) {
        strncpy(path, ".", count - 1);
        path[count - 1] = '\0';
    }
}

static void gfx_screen_resize_ipc_init(void)
{
    char key_path[MAX_PATH];
    char mapping_name[64];
    DWORD error;

    if (gfx_screen_resize_ipc.initialized) {
        return;
    }

    memset(&gfx_screen_resize_ipc, 0, sizeof(gfx_screen_resize_ipc));
    gfx_screen_resize_ipc_get_key_path(key_path, sizeof(key_path));
    screen_resize_ipc_format_name(mapping_name, sizeof(mapping_name), key_path);

    gfx_screen_resize_ipc.mapping = CreateFileMappingA(
            INVALID_HANDLE_VALUE,
            NULL,
            PAGE_READWRITE,
            0,
            sizeof(*gfx_screen_resize_ipc.shared),
            mapping_name);

    if (gfx_screen_resize_ipc.mapping == NULL) {
        gfx_screen_resize_ipc.initialized = true;
        return;
    }

    error = GetLastError();
    gfx_screen_resize_ipc.shared = (struct screen_resize_ipc_shared *) MapViewOfFile(
            gfx_screen_resize_ipc.mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(*gfx_screen_resize_ipc.shared));

    if (gfx_screen_resize_ipc.shared == NULL) {
        CloseHandle(gfx_screen_resize_ipc.mapping);
        gfx_screen_resize_ipc.mapping = NULL;
        gfx_screen_resize_ipc.initialized = true;
        return;
    }

    if (error != ERROR_ALREADY_EXISTS) {
        memset(gfx_screen_resize_ipc.shared, 0, sizeof(*gfx_screen_resize_ipc.shared));
    }

    gfx_screen_resize_ipc.last_command_seq = gfx_screen_resize_ipc.shared->command_seq;
    gfx_screen_resize_ipc.initialized = true;
}

static void gfx_screen_resize_ipc_publish(
        const struct gfx_screen_resize_status *status,
        bool valid)
{
    struct gfx_screen_resize_config *cfg;

    gfx_screen_resize_ipc_init();

    if (gfx_screen_resize_ipc.shared == NULL) {
        return;
    }

    cfg = &gfx_config.screenresize;
    gfx_screen_resize_ipc.shared->api_version = SCREEN_RESIZE_IPC_API_VERSION;
    gfx_screen_resize_ipc.shared->enable = cfg->enable ? 1 : 0;
    gfx_screen_resize_ipc.shared->scale_x = cfg->scale_x;
    gfx_screen_resize_ipc.shared->scale_y = cfg->scale_y;
    gfx_screen_resize_ipc.shared->offset_x = cfg->offset_x;
    gfx_screen_resize_ipc.shared->offset_y = cfg->offset_y;
    gfx_screen_resize_ipc.shared->linear_filter = cfg->linear_filter ? 1 : 0;
    gfx_screen_resize_ipc.shared->keep_aspect_ratio = cfg->keep_aspect_ratio ? 1 : 0;
    gfx_screen_resize_ipc.shared->reset = 0;
    gfx_screen_resize_ipc.shared->status_valid = valid ? 1 : 0;

    if (valid && status != NULL) {
        gfx_screen_resize_ipc.shared->backbuffer_width = status->backbuffer_width;
        gfx_screen_resize_ipc.shared->backbuffer_height = status->backbuffer_height;
        gfx_screen_resize_ipc.shared->display_width = status->display_width;
        gfx_screen_resize_ipc.shared->display_height = status->display_height;
        gfx_screen_resize_ipc.shared->content_left = status->content_left;
        gfx_screen_resize_ipc.shared->content_top = status->content_top;
        gfx_screen_resize_ipc.shared->content_width = status->content_width;
        gfx_screen_resize_ipc.shared->content_height = status->content_height;
        gfx_screen_resize_ipc.shared->auto_fit_active = status->auto_fit_active ? 1 : 0;
    } else {
        gfx_screen_resize_ipc.shared->backbuffer_width = 0;
        gfx_screen_resize_ipc.shared->backbuffer_height = 0;
        gfx_screen_resize_ipc.shared->display_width = 0;
        gfx_screen_resize_ipc.shared->display_height = 0;
        gfx_screen_resize_ipc.shared->content_left = 0;
        gfx_screen_resize_ipc.shared->content_top = 0;
        gfx_screen_resize_ipc.shared->content_width = 0;
        gfx_screen_resize_ipc.shared->content_height = 0;
        gfx_screen_resize_ipc.shared->auto_fit_active = 0;
    }

    InterlockedIncrement(&gfx_screen_resize_ipc.shared->publish_seq);
}

static void gfx_screen_resize_ipc_pump_commands(void)
{
    struct gfx_screen_resize_config *cfg;
    LONG seq;
    uint16_t toggle_key;

    gfx_screen_resize_ipc_init();

    if (gfx_screen_resize_ipc.shared == NULL) {
        return;
    }

    seq = gfx_screen_resize_ipc.shared->command_seq;

    if (seq == gfx_screen_resize_ipc.last_command_seq) {
        return;
    }

    cfg = &gfx_config.screenresize;
    toggle_key = cfg->toggle_key;

    if (gfx_screen_resize_ipc.shared->reset != 0) {
        gfx_screen_resize_config_set_defaults(cfg);
        cfg->toggle_key = toggle_key;
    } else {
        cfg->enable = gfx_screen_resize_ipc.shared->enable != 0;
        cfg->scale_x = gfx_screen_resize_ipc.shared->scale_x;
        cfg->scale_y = gfx_screen_resize_ipc.shared->scale_y;
        cfg->offset_x = gfx_screen_resize_ipc.shared->offset_x;
        cfg->offset_y = gfx_screen_resize_ipc.shared->offset_y;
        cfg->linear_filter = gfx_screen_resize_ipc.shared->linear_filter != 0;
        cfg->keep_aspect_ratio = gfx_screen_resize_ipc.shared->keep_aspect_ratio != 0;

        if (cfg->keep_aspect_ratio) {
            cfg->scale_y = cfg->scale_x;
        }
    }

    gfx_d3d9_screen_resize_invalidate_runtime();
    gfx_screen_resize_ipc.last_command_seq = seq;
    InterlockedExchange(&gfx_screen_resize_ipc.shared->command_ack, seq);
}

static float gfx_screen_resize_load_float(
        const wchar_t *filename,
        const wchar_t *section,
        const wchar_t *key,
        float default_value)
{
    wchar_t value[32];
    float result;

    assert(filename != NULL);
    assert(section != NULL);
    assert(key != NULL);

    result = default_value;

    GetPrivateProfileStringW(
            section,
            key,
            L"",
            value,
            _countof(value),
            filename);

    if (value[0] != L'\0') {
        swscanf(value, L"%f", &result);
    }

    return result;
}

void gfx_screen_resize_config_set_defaults(struct gfx_screen_resize_config *cfg)
{
    assert(cfg != NULL);

    cfg->enable = false;
    cfg->toggle_key = 0;
    cfg->scale_x = 1.0f;
    cfg->scale_y = 1.0f;
    cfg->offset_x = 0;
    cfg->offset_y = 0;
    cfg->linear_filter = true;
    cfg->keep_aspect_ratio = false;
}

void gfx_screen_resize_config_load(
        struct gfx_screen_resize_config *cfg,
        const wchar_t *filename)
{
    assert(cfg != NULL);
    assert(filename != NULL);

    gfx_screen_resize_config_set_defaults(cfg);

    cfg->enable = GetPrivateProfileIntW(
            L"screenresize",
            L"enable",
            cfg->enable,
            filename);
    cfg->toggle_key = (uint16_t) GetPrivateProfileIntW(
            L"screenresize",
            L"toggleKey",
            cfg->toggle_key,
            filename);
    cfg->scale_x = gfx_screen_resize_load_float(
            filename,
            L"screenresize",
            L"scaleX",
            cfg->scale_x);
    cfg->scale_y = gfx_screen_resize_load_float(
            filename,
            L"screenresize",
            L"scaleY",
            cfg->scale_y);
    cfg->offset_x = GetPrivateProfileIntW(
            L"screenresize",
            L"offsetX",
            cfg->offset_x,
            filename);
    cfg->offset_y = GetPrivateProfileIntW(
            L"screenresize",
            L"offsetY",
            cfg->offset_y,
            filename);
    cfg->linear_filter = GetPrivateProfileIntW(
            L"screenresize",
            L"linearFilter",
            cfg->linear_filter,
            filename);
    cfg->keep_aspect_ratio = GetPrivateProfileIntW(
            L"screenresize",
            L"keepAspect",
            cfg->keep_aspect_ratio,
            filename);
}

void gfx_screen_resize_handle_hotkey(void)
{
    struct gfx_screen_resize_config *cfg;
    SHORT toggle_state;

    cfg = &gfx_config.screenresize;

    gfx_screen_resize_ipc_pump_commands();

    if (cfg->toggle_key != 0) {
        toggle_state = GetAsyncKeyState((int) cfg->toggle_key);

        if ((toggle_state & 0x0001) != 0) {
            cfg->enable = !cfg->enable;

            if (cfg->enable) {
                dprintf("Gfx ScreenResize: runtime toggle enabled\n");
            } else {
                dprintf("Gfx ScreenResize: runtime toggle disabled\n");
                gfx_d3d9_screen_resize_invalidate_runtime();
            }
        }
    }

    gfx_screen_resize_ipc_publish(NULL, false);
}

struct gfx_screen_resize_config *gfx_screen_resize_get_runtime_config(void)
{
    return &gfx_config.screenresize;
}

bool gfx_screen_resize_runtime_is_available(void)
{
    return gfx_d3d9_screen_resize_runtime_is_available();
}

bool gfx_screen_resize_get_runtime_status(struct gfx_screen_resize_status *status)
{
    return gfx_d3d9_screen_resize_get_cached_status(status);
}

void gfx_screen_resize_publish_runtime_status(
        const struct gfx_screen_resize_status *status,
        bool valid)
{
    gfx_screen_resize_ipc_publish(status, valid);
}
