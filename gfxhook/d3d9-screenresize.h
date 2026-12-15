#pragma once

#include <windows.h>
#include <d3d9.h>

#include "gfxhook/gfx.h"

struct gfx_d3d9_screen_resize;

HRESULT gfx_d3d9_screen_resize_create(
        struct gfx_d3d9_screen_resize **resize,
        IDirect3DDevice9 *device);

void gfx_d3d9_screen_resize_on_reset(struct gfx_d3d9_screen_resize *resize);

void gfx_d3d9_screen_resize_on_reset_complete(
        struct gfx_d3d9_screen_resize *resize,
        HRESULT hr);

void gfx_d3d9_screen_resize_end_scene(struct gfx_d3d9_screen_resize *resize);

void gfx_d3d9_screen_resize_invalidate_runtime(void);

bool gfx_d3d9_screen_resize_runtime_is_available(void);

bool gfx_d3d9_screen_resize_get_cached_status(
        struct gfx_screen_resize_status *status);
