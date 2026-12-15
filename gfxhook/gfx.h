#pragma once

#include <windows.h>

#include <stdbool.h>

#include "screenresize.h"

struct gfx_config {
    bool enable;
    bool windowed;
    bool framed;
    bool resizable;
    bool force_d3d9ex;
    bool force_d3d9ex_flipex;
    bool custom_d3d9;
    bool borderless_windowed;
    bool overlay_compat;
    int monitor;
    wchar_t custom_d3d9_path[MAX_PATH];
    struct gfx_screen_resize_config screenresize;
};

extern struct gfx_config gfx_config;

void gfx_hook_init(const struct gfx_config *cfg);
