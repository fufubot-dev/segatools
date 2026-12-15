#pragma once

#include <windows.h>
#include <d3d9.h>

#include "overlay/overlay-panel.h"

#ifdef __cplusplus
extern "C" {
#endif

enum overlay_backend_type {
    OVERLAY_BACKEND_NONE,
    OVERLAY_BACKEND_D3D9,
    OVERLAY_BACKEND_DXGI,
};

void overlay_hook_init(void);
bool overlay_is_enabled(void);
void overlay_set_main_window(HWND hwnd);

void overlay_d3d9_attach_device(IDirect3DDevice9 *device, HWND hwnd);
void overlay_d3d9_pre_reset(IDirect3DDevice9 *device);
void overlay_d3d9_post_reset(IDirect3DDevice9 *device, HRESULT hr);
void overlay_d3d9_render(IDirect3DDevice9 *device);

#ifdef __cplusplus
}
#endif
