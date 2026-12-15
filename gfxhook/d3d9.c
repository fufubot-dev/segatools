#include <windows.h>
#include <d3d9.h>
#include <shlwapi.h>

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "hook/table.h"

#include "hooklib/dll.h"

#include "gfxhook/d3d9-screenresize.h"
#include "gfxhook/gfx.h"
#include "gfxhook/util.h"

#include "overlay/overlay.h"

#include "util/dprintf.h"

typedef IDirect3D9 * (WINAPI *Direct3DCreate9_t)(UINT sdk_ver);
typedef HRESULT (WINAPI *Direct3DCreate9Ex_t)(UINT sdk_ver, IDirect3D9Ex **d3d9ex);

/*
 * 这里不再使用 com_proxy 包装 COM 对象，而是直接改写真实对象的 vtable。
 * 这样可以和其他同样 hook DX9 的 DLL 形成链式调用，降低多重 hook 时崩溃的概率。
 */

static HRESULT STDMETHODCALLTYPE my_IDirect3D9_CreateDevice(
        IDirect3D9 *self,
        UINT adapter,
        D3DDEVTYPE type,
        HWND hwnd,
        DWORD flags,
        D3DPRESENT_PARAMETERS *pp,
        IDirect3DDevice9 **pdev);
static HRESULT STDMETHODCALLTYPE my_IDirect3D9Ex_CreateDevice(
        IDirect3D9Ex *self,
        UINT adapter,
        D3DDEVTYPE type,
        HWND hwnd,
        DWORD flags,
        D3DPRESENT_PARAMETERS *pp,
        IDirect3DDevice9 **pdev);
static HRESULT STDMETHODCALLTYPE my_IDirect3D9Ex_CreateDeviceEx(
        IDirect3D9Ex *self,
        UINT adapter,
        D3DDEVTYPE type,
        HWND hwnd,
        DWORD flags,
        D3DPRESENT_PARAMETERS *pp,
        D3DDISPLAYMODEEX *mode,
        IDirect3DDevice9Ex **pdev);
static HRESULT STDMETHODCALLTYPE my_IDirect3DDevice9_EndScene(
        IDirect3DDevice9 *self);
static HRESULT STDMETHODCALLTYPE my_IDirect3DDevice9Ex_EndScene(
        IDirect3DDevice9Ex *self);
static HRESULT STDMETHODCALLTYPE my_IDirect3DDevice9_Present(
        IDirect3DDevice9 *self,
        const RECT *source_rect,
        const RECT *dest_rect,
        HWND dest_window_override,
        const RGNDATA *dirty_region);
static HRESULT STDMETHODCALLTYPE my_IDirect3DDevice9Ex_Present(
        IDirect3DDevice9Ex *self,
        const RECT *source_rect,
        const RECT *dest_rect,
        HWND dest_window_override,
        const RGNDATA *dirty_region);
static HRESULT STDMETHODCALLTYPE my_IDirect3DDevice9_Reset(
        IDirect3DDevice9 *self,
        D3DPRESENT_PARAMETERS *pp);
static HRESULT STDMETHODCALLTYPE my_IDirect3DDevice9Ex_Reset(
        IDirect3DDevice9Ex *self,
        D3DPRESENT_PARAMETERS *pp);
static HRESULT STDMETHODCALLTYPE my_IDirect3DDevice9Ex_ResetEx(
        IDirect3DDevice9Ex *self,
        D3DPRESENT_PARAMETERS *pp,
        D3DDISPLAYMODEEX *mode);
static HRESULT gfx_d3d9_hook_api(IDirect3D9 *api);
static HRESULT gfx_d3d9_hook_api_ex(IDirect3D9Ex *api);
static IDirect3D9 *gfx_d3d9_try_create9ex(UINT sdk_ver);
static bool gfx_d3d9_prepare_flipex_params(D3DPRESENT_PARAMETERS *pp);
static HRESULT gfx_d3d9_hook_device(HWND hwnd, IDirect3DDevice9 *device);
static HRESULT gfx_d3d9_hook_device_ex(HWND hwnd, IDirect3DDevice9Ex *device);
static void gfx_d3d9_attach_runtime(HWND hwnd, IDirect3DDevice9 *device);
static bool gfx_d3d9_use_backbuffer_resize(void);
static void gfx_d3d9_apply_present_params(HWND hwnd, D3DPRESENT_PARAMETERS *pp);
static void gfx_d3d9_apply_window_style(HWND hwnd, D3DPRESENT_PARAMETERS *pp);
static void gfx_d3d9_get_target_window_size(
        HWND hwnd,
        D3DPRESENT_PARAMETERS *pp,
        UINT *width,
        UINT *height);
static UINT gfx_d3d9_resolve_adapter(UINT requested, UINT max_adapter);
static const char *gfx_d3d9_swap_effect_name(D3DSWAPEFFECT effect);
static void gfx_d3d9_log_present_params(
        const char *label,
        const D3DPRESENT_PARAMETERS *pp);
static void gfx_d3d9_before_present(
        IDirect3DDevice9 *device,
        HWND dest_window_override);
static void gfx_d3d9_prepare_reset(
        IDirect3DDevice9 *device,
        D3DPRESENT_PARAMETERS *pp);
static void gfx_d3d9_complete_reset(
        IDirect3DDevice9 *device,
        D3DPRESENT_PARAMETERS *pp,
        HRESULT hr);
static void gfx_d3d9_finish_reset(D3DPRESENT_PARAMETERS *pp, HRESULT hr);
static void gfx_d3d9_save_present_params(
        const D3DPRESENT_PARAMETERS *pp);
static HRESULT gfx_d3d9_recover_lost_device(
        IDirect3DDevice9 *device,
        bool ex);
static HMODULE gfx_d3d9_load_runtime_module(void);
static void gfx_d3d9_capture_runtime_version(HMODULE runtime);
static HWND gfx_d3d9_resolve_present_window(
        IDirect3DDevice9 *device,
        HWND dest_window_override);
static void gfx_d3d9_log_hook_target(const char *name, void *target);

static struct gfx_d3d9_screen_resize *gfx_d3d9_resize;
static Direct3DCreate9_t next_Direct3DCreate9;
static Direct3DCreate9Ex_t next_Direct3DCreate9Ex;
static IDirect3D9Vtbl *gfx_d3d9_vtbl;
static IDirect3D9ExVtbl *gfx_d3d9ex_vtbl;
static IDirect3DDevice9Vtbl *gfx_d3d9_device_vtbl;
static IDirect3DDevice9ExVtbl *gfx_d3d9ex_device_vtbl;
static bool gfx_d3d9_runtime_uses_ex_api;
static bool gfx_d3d9_runtime_uses_flipex_swap;
static bool gfx_d3d9_runtime_uses_dxvk_api;
static bool gfx_d3d9_runtime_uses_custom_api;
static char gfx_d3d9_runtime_version_string[64];
static char gfx_d3d9_runtime_module_name_string[MAX_PATH];
static HWND gfx_d3d9_hwnd;
static D3DPRESENT_PARAMETERS gfx_d3d9_last_present_params;
static bool gfx_d3d9_have_last_present_params;
static bool gfx_d3d9_recovering_lost_device;
static HRESULT (STDMETHODCALLTYPE *next_IDirect3D9_CreateDevice)(
        IDirect3D9 *self,
        UINT adapter,
        D3DDEVTYPE type,
        HWND hwnd,
        DWORD flags,
        D3DPRESENT_PARAMETERS *pp,
        IDirect3DDevice9 **pdev);
static HRESULT (STDMETHODCALLTYPE *next_IDirect3D9Ex_CreateDevice)(
        IDirect3D9Ex *self,
        UINT adapter,
        D3DDEVTYPE type,
        HWND hwnd,
        DWORD flags,
        D3DPRESENT_PARAMETERS *pp,
        IDirect3DDevice9 **pdev);
static HRESULT (STDMETHODCALLTYPE *next_IDirect3D9Ex_CreateDeviceEx)(
        IDirect3D9Ex *self,
        UINT adapter,
        D3DDEVTYPE type,
        HWND hwnd,
        DWORD flags,
        D3DPRESENT_PARAMETERS *pp,
        D3DDISPLAYMODEEX *mode,
        IDirect3DDevice9Ex **pdev);
static HRESULT (STDMETHODCALLTYPE *next_IDirect3DDevice9_EndScene)(
        IDirect3DDevice9 *self);
static HRESULT (STDMETHODCALLTYPE *next_IDirect3DDevice9_Present)(
        IDirect3DDevice9 *self,
        const RECT *source_rect,
        const RECT *dest_rect,
        HWND dest_window_override,
        const RGNDATA *dirty_region);
static HRESULT (STDMETHODCALLTYPE *next_IDirect3DDevice9_Reset)(
        IDirect3DDevice9 *self,
        D3DPRESENT_PARAMETERS *pp);
static HRESULT (STDMETHODCALLTYPE *next_IDirect3DDevice9Ex_Present)(
        IDirect3DDevice9Ex *self,
        const RECT *source_rect,
        const RECT *dest_rect,
        HWND dest_window_override,
        const RGNDATA *dirty_region);
static HRESULT (STDMETHODCALLTYPE *next_IDirect3DDevice9Ex_Reset)(
        IDirect3DDevice9Ex *self,
        D3DPRESENT_PARAMETERS *pp);
static HRESULT (STDMETHODCALLTYPE *next_IDirect3DDevice9Ex_ResetEx)(
        IDirect3DDevice9Ex *self,
        D3DPRESENT_PARAMETERS *pp,
        D3DDISPLAYMODEEX *mode);

static const struct hook_symbol gfx_hooks[] = {
    {
        .name   = "Direct3DCreate9",
        .patch  = Direct3DCreate9,
        .link   = (void **) &next_Direct3DCreate9,
    }, {
        .name   = "Direct3DCreate9Ex",
        .patch  = Direct3DCreate9Ex,
        .link   = (void **) &next_Direct3DCreate9Ex,
    },
};

void gfx_d3d9_hook_init(const struct gfx_config *cfg, HINSTANCE self)
{
    HMODULE d3d9;

    d3d9 = NULL;

    assert(cfg != NULL);

    gfx_d3d9_runtime_uses_ex_api = false;
    gfx_d3d9_runtime_uses_flipex_swap = false;
    gfx_d3d9_runtime_uses_dxvk_api = false;
    gfx_d3d9_runtime_uses_custom_api = false;
    gfx_d3d9_runtime_version_string[0] = '\0';
    gfx_d3d9_runtime_module_name_string[0] = '\0';
    gfx_d3d9_have_last_present_params = false;
    gfx_d3d9_recovering_lost_device = false;

    if (!cfg->enable) {
        return;
    }

    memcpy(&gfx_config, cfg, sizeof(*cfg));
    hook_table_apply(NULL, "d3d9.dll", gfx_hooks, _countof(gfx_hooks));

    if (next_Direct3DCreate9 == NULL || next_Direct3DCreate9Ex == NULL) {
        d3d9 = gfx_d3d9_load_runtime_module();

        if (d3d9 == NULL) {
            dprintf("Gfx: d3d9.dll not found or failed initialization\n");
            goto fail;
        }

        gfx_d3d9_capture_runtime_version(d3d9);

        if (next_Direct3DCreate9 == NULL) {
            next_Direct3DCreate9 = (Direct3DCreate9_t) GetProcAddress(
                    d3d9,
                    "Direct3DCreate9");
        }

        if (next_Direct3DCreate9Ex == NULL) {
            next_Direct3DCreate9Ex = (Direct3DCreate9Ex_t) GetProcAddress(
                    d3d9,
                    "Direct3DCreate9Ex");
        }

        if (next_Direct3DCreate9 == NULL) {
            dprintf("Gfx: Direct3DCreate9 not found in loaded d3d9.dll\n");
            goto fail;
        }

        if (next_Direct3DCreate9Ex == NULL) {
            dprintf("Gfx: Direct3DCreate9Ex not found in loaded d3d9.dll\n");
        }
    }

    if (self != NULL && !gfx_config.overlay_compat) {
        dll_hook_push(self, L"d3d9.dll");
    } else if (gfx_config.overlay_compat) {
        dprintf("Gfx: overlay compatibility mode enabled, not redirecting d3d9.dll\n");
    }

    return;

fail:
    if (d3d9 != NULL) {
        FreeLibrary(d3d9);
    }
}

static HMODULE gfx_d3d9_load_runtime_module(void)
{
    HMODULE runtime;

    runtime = NULL;
    gfx_d3d9_runtime_uses_dxvk_api = false;
    gfx_d3d9_runtime_uses_custom_api = false;

    if (gfx_config.custom_d3d9 && gfx_config.custom_d3d9_path[0] != L'\0') {
        dprintf(
                "Gfx: custom D3D9 runtime enabled, loading from %S\n",
                gfx_config.custom_d3d9_path);
        runtime = LoadLibraryW(gfx_config.custom_d3d9_path);

        if (runtime != NULL) {
            gfx_d3d9_runtime_uses_custom_api = true;
            return runtime;
        }

        dprintf(
                "Gfx: failed to load custom D3D9 runtime %S, falling back to system d3d9.dll\n",
                gfx_config.custom_d3d9_path);
    }

    return LoadLibraryW(L"d3d9.dll");
}

static void gfx_d3d9_capture_runtime_version(HMODULE runtime)
{
    wchar_t path[MAX_PATH];
    const wchar_t *base;
    DWORD handle;
    DWORD size;
    VS_FIXEDFILEINFO *ffi;
    UINT ffi_len;
    void *version_data;

    gfx_d3d9_runtime_version_string[0] = '\0';

    if (runtime == NULL) {
        return;
    }

    if (GetModuleFileNameW(runtime, path, _countof(path)) == 0) {
        return;
    }

    base = wcsrchr(path, L'\\');
    if (base != NULL) {
        base++;
    } else {
        base = path;
    }

    WideCharToMultiByte(
            CP_UTF8,
            0,
            base,
            -1,
            gfx_d3d9_runtime_module_name_string,
            (int) sizeof(gfx_d3d9_runtime_module_name_string),
            NULL,
            NULL);
    gfx_d3d9_runtime_module_name_string[
            sizeof(gfx_d3d9_runtime_module_name_string) - 1] = '\0';
    gfx_d3d9_runtime_uses_dxvk_api =
            gfx_d3d9_runtime_module_name_string[0] != '\0'
            && StrStrIA(gfx_d3d9_runtime_module_name_string, "dxvk") != NULL;

    handle = 0;
    size = GetFileVersionInfoSizeW(path, &handle);
    if (size == 0) {
        return;
    }

    version_data = malloc(size);
    if (version_data == NULL) {
        return;
    }

    if (!GetFileVersionInfoW(path, 0, size, version_data)) {
        free(version_data);
        return;
    }

    ffi = NULL;
    ffi_len = 0;

    if (!VerQueryValueW(version_data, L"\\", (LPVOID *) &ffi, &ffi_len)
            || ffi == NULL
            || ffi_len < sizeof(*ffi)) {
        free(version_data);
        return;
    }

    snprintf(
            gfx_d3d9_runtime_version_string,
            sizeof(gfx_d3d9_runtime_version_string),
            "%u.%u.%u.%u",
            HIWORD(ffi->dwFileVersionMS),
            LOWORD(ffi->dwFileVersionMS),
            HIWORD(ffi->dwFileVersionLS),
            LOWORD(ffi->dwFileVersionLS));
    gfx_d3d9_runtime_version_string[
            sizeof(gfx_d3d9_runtime_version_string) - 1] = '\0';

    free(version_data);
}

IDirect3D9 * WINAPI Direct3DCreate9(UINT sdk_ver)
{
    IDirect3D9 *api;
    HRESULT hr;

    dprintf("Gfx: Direct3DCreate9 hook hit\n");

    if (gfx_config.force_d3d9ex) {
        api = gfx_d3d9_try_create9ex(sdk_ver);

        if (api != NULL) {
            gfx_d3d9_runtime_uses_ex_api = true;
            dprintf("Gfx: force_d3d9ex succeeded, returning IDirect3D9Ex as IDirect3D9\n");
            return api;
        }

        dprintf("Gfx: force_d3d9ex failed, falling back to Direct3DCreate9\n");
    }

    if (next_Direct3DCreate9 == NULL) {
        dprintf("Gfx: next_Direct3DCreate9 == NULL\n");
        return NULL;
    }

    api = next_Direct3DCreate9(sdk_ver);

    if (api == NULL) {
        dprintf("Gfx: next_Direct3DCreate9 returned NULL\n");
        return NULL;
    }

    hr = gfx_d3d9_hook_api(api);

    if (FAILED(hr)) {
        dprintf("Gfx: failed to hook IDirect3D9 vtable: %x\n", (int) hr);
        IDirect3D9_Release(api);
        return NULL;
    }

    return api;
}

static IDirect3D9 *gfx_d3d9_try_create9ex(UINT sdk_ver)
{
    IDirect3D9Ex *api;
    HRESULT hr;

    api = NULL;

    if (next_Direct3DCreate9Ex == NULL) {
        return NULL;
    }

    hr = next_Direct3DCreate9Ex(sdk_ver, &api);

    if (FAILED(hr)) {
        dprintf("Gfx: force_d3d9ex Direct3DCreate9Ex failed: %x\n", (int) hr);
        return NULL;
    }

    if (api == NULL) {
        dprintf("Gfx: force_d3d9ex Direct3DCreate9Ex returned NULL interface\n");
        return NULL;
    }

    hr = gfx_d3d9_hook_api_ex(api);

    if (FAILED(hr)) {
        dprintf("Gfx: force_d3d9ex failed to hook IDirect3D9Ex vtable: %x\n", (int) hr);
        IDirect3D9Ex_Release(api);
        return NULL;
    }

    return (IDirect3D9 *) api;
}

HRESULT WINAPI Direct3DCreate9Ex(UINT sdk_ver, IDirect3D9Ex **d3d9ex)
{
    IDirect3D9Ex *api;
    HRESULT hr;

    dprintf("Gfx: Direct3DCreate9Ex hook hit\n");

    if (next_Direct3DCreate9Ex == NULL) {
        dprintf("Gfx: next_Direct3DCreate9Ex == NULL\n");
        return E_FAIL;
    }

    hr = next_Direct3DCreate9Ex(sdk_ver, d3d9ex);

    if (FAILED(hr)) {
        dprintf("Gfx: next_Direct3DCreate9Ex returned %x\n", (int) hr);
        return hr;
    }

    api = *d3d9ex;

    if (api == NULL) {
        dprintf("Gfx: next_Direct3DCreate9Ex returned NULL interface\n");
        return E_FAIL;
    }

    hr = gfx_d3d9_hook_api_ex(api);

    if (FAILED(hr)) {
        dprintf("Gfx: failed to hook IDirect3D9Ex vtable: %x\n", (int) hr);
        IDirect3D9Ex_Release(api);
        *d3d9ex = NULL;
        return hr;
    }

    return S_OK;
}

static HRESULT gfx_d3d9_hook_api(IDirect3D9 *api)
{
    DWORD old_protect;
    IDirect3D9Vtbl *vtbl;

    assert(api != NULL);

    vtbl = api->lpVtbl;

    /*
     * 同一个 vtable 只打一次补丁，避免重复覆盖自己或反复刷新原始函数指针。
     */
    if (gfx_d3d9_vtbl == vtbl &&
            vtbl->CreateDevice == my_IDirect3D9_CreateDevice) {
        return S_OK;
    }

    gfx_d3d9_log_hook_target("IDirect3D9::CreateDevice", (void *) vtbl->CreateDevice);
    next_IDirect3D9_CreateDevice = vtbl->CreateDevice;

    if (!VirtualProtect(vtbl, sizeof(*vtbl), PAGE_EXECUTE_READWRITE, &old_protect)) {
        dprintf("Gfx: VirtualProtect on IDirect3D9 vtable failed\n");
        return HRESULT_FROM_WIN32(GetLastError());
    }

    vtbl->CreateDevice = my_IDirect3D9_CreateDevice;

    VirtualProtect(vtbl, sizeof(*vtbl), old_protect, &old_protect);
    gfx_d3d9_vtbl = vtbl;

    dprintf("Gfx: installed chained IDirect3D9::CreateDevice hook\n");

    return S_OK;
}

static HRESULT gfx_d3d9_hook_api_ex(IDirect3D9Ex *api)
{
    DWORD old_protect;
    IDirect3D9ExVtbl *vtbl;

    assert(api != NULL);

    vtbl = api->lpVtbl;

    if (gfx_d3d9ex_vtbl == vtbl &&
            vtbl->CreateDevice == my_IDirect3D9Ex_CreateDevice &&
            vtbl->CreateDeviceEx == my_IDirect3D9Ex_CreateDeviceEx) {
        return S_OK;
    }

    gfx_d3d9_log_hook_target("IDirect3D9Ex::CreateDevice", (void *) vtbl->CreateDevice);
    gfx_d3d9_log_hook_target("IDirect3D9Ex::CreateDeviceEx", (void *) vtbl->CreateDeviceEx);

    next_IDirect3D9Ex_CreateDevice = vtbl->CreateDevice;
    next_IDirect3D9Ex_CreateDeviceEx = vtbl->CreateDeviceEx;

    if (!VirtualProtect(vtbl, sizeof(*vtbl), PAGE_EXECUTE_READWRITE, &old_protect)) {
        dprintf("Gfx: VirtualProtect on IDirect3D9Ex vtable failed\n");
        return HRESULT_FROM_WIN32(GetLastError());
    }

    vtbl->CreateDevice = my_IDirect3D9Ex_CreateDevice;
    vtbl->CreateDeviceEx = my_IDirect3D9Ex_CreateDeviceEx;

    VirtualProtect(vtbl, sizeof(*vtbl), old_protect, &old_protect);
    gfx_d3d9ex_vtbl = vtbl;

    dprintf("Gfx: installed chained IDirect3D9Ex CreateDevice hooks\n");

    return S_OK;
}

static HRESULT STDMETHODCALLTYPE my_IDirect3D9_CreateDevice(
        IDirect3D9 *self,
        UINT adapter,
        D3DDEVTYPE type,
        HWND hwnd,
        DWORD flags,
        D3DPRESENT_PARAMETERS *pp,
        IDirect3DDevice9 **pdev)
{
    HRESULT hr;
    UINT max_adapter;

    dprintf("Gfx: IDirect3D9::CreateDevice hook hit\n");

    if (next_IDirect3D9_CreateDevice == NULL) {
        dprintf("Gfx: next_IDirect3D9_CreateDevice == NULL\n");
        return E_FAIL;
    }

    if (gfx_config.windowed || gfx_config.borderless_windowed) {
        gfx_d3d9_apply_present_params(hwnd, pp);
    }

    gfx_d3d9_log_present_params("CreateDevice(D3D9) request", pp);

    max_adapter = IDirect3D9_GetAdapterCount(self);
    adapter = gfx_d3d9_resolve_adapter(gfx_config.monitor, max_adapter);

    hr = next_IDirect3D9_CreateDevice(self, adapter, type, hwnd, flags, pp, pdev);

    if (FAILED(hr)) {
        return hr;
    }

    gfx_d3d9_save_present_params(pp);
    gfx_d3d9_apply_window_style(hwnd, pp);

    return gfx_d3d9_hook_device(hwnd, *pdev);
}

static HRESULT STDMETHODCALLTYPE my_IDirect3D9Ex_CreateDevice(
        IDirect3D9Ex *self,
        UINT adapter,
        D3DDEVTYPE type,
        HWND hwnd,
        DWORD flags,
        D3DPRESENT_PARAMETERS *pp,
        IDirect3DDevice9 **pdev)
{
    D3DPRESENT_PARAMETERS ex_pp;
    IDirect3DDevice9Ex *pdev_ex;
    HRESULT hr;
    UINT max_adapter;

    dprintf("Gfx: IDirect3D9Ex::CreateDevice hook hit\n");

    if (next_IDirect3D9Ex_CreateDevice == NULL) {
        dprintf("Gfx: next_IDirect3D9Ex_CreateDevice == NULL\n");
        return E_FAIL;
    }

    if (gfx_config.windowed || gfx_config.borderless_windowed) {
        gfx_d3d9_apply_present_params(hwnd, pp);
    }

    gfx_d3d9_log_present_params("CreateDevice(D3D9Ex) request", pp);

    ex_pp = *pp;

    if (gfx_config.force_d3d9ex_flipex && gfx_d3d9_prepare_flipex_params(&ex_pp)) {
        pdev_ex = NULL;
        max_adapter = IDirect3D9Ex_GetAdapterCount(self);
        adapter = gfx_d3d9_resolve_adapter(gfx_config.monitor, max_adapter);

        gfx_d3d9_log_present_params("CreateDeviceEx(D3D9Ex FLIPEX) request", &ex_pp);

        hr = next_IDirect3D9Ex_CreateDeviceEx(
                self,
                adapter,
                type,
                hwnd,
                flags,
                &ex_pp,
                NULL,
                &pdev_ex);

        if (SUCCEEDED(hr) && pdev_ex != NULL) {
            gfx_d3d9_runtime_uses_ex_api = true;
            gfx_d3d9_runtime_uses_flipex_swap = true;
            *pdev = (IDirect3DDevice9 *) pdev_ex;
            gfx_d3d9_save_present_params(&ex_pp);
            gfx_d3d9_apply_window_style(hwnd, &ex_pp);
            dprintf("Gfx: force_d3d9ex_flipex succeeded via IDirect3D9Ex::CreateDeviceEx\n");
            return gfx_d3d9_hook_device_ex(hwnd, pdev_ex);
        }

        dprintf(
                "Gfx: force_d3d9ex_flipex CreateDeviceEx failed: %x, falling back to CreateDevice\n",
                (int) hr);
    }

    max_adapter = IDirect3D9Ex_GetAdapterCount(self);
    adapter = gfx_d3d9_resolve_adapter(gfx_config.monitor, max_adapter);

    hr = next_IDirect3D9Ex_CreateDevice(self, adapter, type, hwnd, flags, pp, pdev);

    if (FAILED(hr)) {
        return hr;
    }

    gfx_d3d9_runtime_uses_ex_api = true;
    gfx_d3d9_runtime_uses_flipex_swap = false;

    gfx_d3d9_save_present_params(pp);
    gfx_d3d9_apply_window_style(hwnd, pp);

    return gfx_d3d9_hook_device(hwnd, *pdev);
}

static HRESULT STDMETHODCALLTYPE my_IDirect3D9Ex_CreateDeviceEx(
        IDirect3D9Ex *self,
        UINT adapter,
        D3DDEVTYPE type,
        HWND hwnd,
        DWORD flags,
        D3DPRESENT_PARAMETERS *pp,
        D3DDISPLAYMODEEX *mode,
        IDirect3DDevice9Ex **pdev)
{
    HRESULT hr;
    UINT max_adapter;

    dprintf("Gfx: IDirect3D9Ex::CreateDeviceEx hook hit\n");

    if (next_IDirect3D9Ex_CreateDeviceEx == NULL) {
        dprintf("Gfx: next_IDirect3D9Ex_CreateDeviceEx == NULL\n");
        return E_FAIL;
    }

    if (gfx_config.windowed || gfx_config.borderless_windowed) {
        gfx_d3d9_apply_present_params(hwnd, pp);
    }

    gfx_d3d9_log_present_params("CreateDeviceEx(D3D9Ex) request", pp);

    max_adapter = IDirect3D9Ex_GetAdapterCount(self);
    adapter = gfx_d3d9_resolve_adapter(gfx_config.monitor, max_adapter);

    hr = next_IDirect3D9Ex_CreateDeviceEx(
            self,
            adapter,
            type,
            hwnd,
            flags,
            pp,
            mode,
            pdev);

    if (FAILED(hr)) {
        return hr;
    }

    gfx_d3d9_runtime_uses_ex_api = true;
    gfx_d3d9_runtime_uses_flipex_swap = pp != NULL && pp->SwapEffect == D3DSWAPEFFECT_FLIPEX;

    gfx_d3d9_save_present_params(pp);
    gfx_d3d9_apply_window_style(hwnd, pp);

    return gfx_d3d9_hook_device_ex(hwnd, *pdev);
}

static HRESULT gfx_d3d9_hook_device(HWND hwnd, IDirect3DDevice9 *device)
{
    DWORD old_protect;
    IDirect3DDevice9Vtbl *vtbl;

    assert(device != NULL);

    vtbl = device->lpVtbl;
    gfx_d3d9_hwnd = hwnd;
    /*
     * 设备对象共享同一份 vtable 的情况很常见，因此这里按 vtable 去重。
     */
    if (gfx_d3d9_device_vtbl == vtbl &&
            vtbl->EndScene == my_IDirect3DDevice9_EndScene &&
            vtbl->Present == my_IDirect3DDevice9_Present &&
            vtbl->Reset == my_IDirect3DDevice9_Reset) {
        overlay_set_main_window(hwnd);
        overlay_d3d9_attach_device(device, hwnd);
        return S_OK;
    }

    gfx_d3d9_log_hook_target("IDirect3DDevice9::EndScene", (void *) vtbl->EndScene);
    gfx_d3d9_log_hook_target("IDirect3DDevice9::Present", (void *) vtbl->Present);
    gfx_d3d9_log_hook_target("IDirect3DDevice9::Reset", (void *) vtbl->Reset);

    /*
     * 保存当前设备函数，保证 overlay/resize 逻辑执行后还能回到原始渲染链。
     */
    next_IDirect3DDevice9_EndScene = vtbl->EndScene;
    next_IDirect3DDevice9_Present = vtbl->Present;
    next_IDirect3DDevice9_Reset = vtbl->Reset;

    if (!VirtualProtect(vtbl, sizeof(*vtbl), PAGE_EXECUTE_READWRITE, &old_protect)) {
        dprintf("Gfx: VirtualProtect on D3D9 device vtable failed\n");
        return HRESULT_FROM_WIN32(GetLastError());
    }

    vtbl->EndScene = my_IDirect3DDevice9_EndScene;
    vtbl->Present = my_IDirect3DDevice9_Present;
    vtbl->Reset = my_IDirect3DDevice9_Reset;

    VirtualProtect(vtbl, sizeof(*vtbl), old_protect, &old_protect);
    gfx_d3d9_device_vtbl = vtbl;

    gfx_d3d9_attach_runtime(hwnd, device);

    dprintf("Gfx: installed chained D3D9 EndScene/Present/Reset hooks\n");

    return S_OK;
}

static HRESULT gfx_d3d9_hook_device_ex(HWND hwnd, IDirect3DDevice9Ex *device)
{
    DWORD old_protect;
    IDirect3DDevice9ExVtbl *vtbl;

    assert(device != NULL);

    vtbl = device->lpVtbl;
    gfx_d3d9_hwnd = hwnd;
    if (gfx_d3d9ex_device_vtbl == vtbl &&
            vtbl->EndScene == my_IDirect3DDevice9Ex_EndScene &&
            vtbl->Present == my_IDirect3DDevice9Ex_Present &&
            vtbl->Reset == my_IDirect3DDevice9Ex_Reset &&
            vtbl->ResetEx == my_IDirect3DDevice9Ex_ResetEx) {
        overlay_set_main_window(hwnd);
        overlay_d3d9_attach_device((IDirect3DDevice9 *) device, hwnd);
        return S_OK;
    }

    gfx_d3d9_log_hook_target("IDirect3DDevice9Ex::EndScene", (void *) vtbl->EndScene);
    gfx_d3d9_log_hook_target("IDirect3DDevice9Ex::Present", (void *) vtbl->Present);
    gfx_d3d9_log_hook_target("IDirect3DDevice9Ex::Reset", (void *) vtbl->Reset);
    gfx_d3d9_log_hook_target("IDirect3DDevice9Ex::ResetEx", (void *) vtbl->ResetEx);

    next_IDirect3DDevice9_EndScene = (HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *))
            vtbl->EndScene;
    next_IDirect3DDevice9Ex_Present = vtbl->Present;
    next_IDirect3DDevice9Ex_Reset = vtbl->Reset;
    next_IDirect3DDevice9Ex_ResetEx = vtbl->ResetEx;

    if (!VirtualProtect(vtbl, sizeof(*vtbl), PAGE_EXECUTE_READWRITE, &old_protect)) {
        dprintf("Gfx: VirtualProtect on D3D9Ex device vtable failed\n");
        return HRESULT_FROM_WIN32(GetLastError());
    }

    vtbl->EndScene = my_IDirect3DDevice9Ex_EndScene;
    vtbl->Present = my_IDirect3DDevice9Ex_Present;
    vtbl->Reset = my_IDirect3DDevice9Ex_Reset;
    vtbl->ResetEx = my_IDirect3DDevice9Ex_ResetEx;

    VirtualProtect(vtbl, sizeof(*vtbl), old_protect, &old_protect);
    gfx_d3d9ex_device_vtbl = vtbl;

    gfx_d3d9_attach_runtime(hwnd, (IDirect3DDevice9 *) device);

    dprintf("Gfx: installed chained D3D9Ex EndScene/Present/Reset hooks\n");

    return S_OK;
}

static HRESULT STDMETHODCALLTYPE my_IDirect3DDevice9_EndScene(
        IDirect3DDevice9 *self)
{
    if (next_IDirect3DDevice9_EndScene == NULL) {
        return S_OK;
    }

    return next_IDirect3DDevice9_EndScene(self);
}

static HRESULT STDMETHODCALLTYPE my_IDirect3DDevice9Ex_EndScene(
        IDirect3DDevice9Ex *self)
{
    return my_IDirect3DDevice9_EndScene((IDirect3DDevice9 *) self);
}

static HRESULT STDMETHODCALLTYPE my_IDirect3DDevice9_Present(
        IDirect3DDevice9 *self,
        const RECT *source_rect,
        const RECT *dest_rect,
        HWND dest_window_override,
        const RGNDATA *dirty_region)
{
    HRESULT hr;

    // 渲染overlay
    gfx_d3d9_before_present(self, dest_window_override);

    if (next_IDirect3DDevice9_Present == NULL) {
        return S_OK;
    }

    hr = next_IDirect3DDevice9_Present(
            self,
            source_rect,
            dest_rect,
            dest_window_override,
            dirty_region);

    if (hr == D3DERR_DEVICELOST) {
        dprintf("Gfx: D3D9 Present returned DEVICELOST, attempting reset\n");
        return gfx_d3d9_recover_lost_device(self, false);
    }

    return hr;
}

static HRESULT STDMETHODCALLTYPE my_IDirect3DDevice9Ex_Present(
        IDirect3DDevice9Ex *self,
        const RECT *source_rect,
        const RECT *dest_rect,
        HWND dest_window_override,
        const RGNDATA *dirty_region)
{
    HRESULT hr;

    // 渲染overlay
    gfx_d3d9_before_present((IDirect3DDevice9 *) self, dest_window_override);

    if (next_IDirect3DDevice9Ex_Present == NULL) {
        return S_OK;
    }

    hr = next_IDirect3DDevice9Ex_Present(
            self,
            source_rect,
            dest_rect,
            dest_window_override,
            dirty_region);

    if (hr == D3DERR_DEVICELOST) {
        dprintf("Gfx: D3D9Ex Present returned DEVICELOST, attempting reset\n");
        return gfx_d3d9_recover_lost_device((IDirect3DDevice9 *) self, true);
    }

    return hr;
}

static HRESULT STDMETHODCALLTYPE my_IDirect3DDevice9_Reset(
        IDirect3DDevice9 *self,
        D3DPRESENT_PARAMETERS *pp)
{
    HRESULT hr;

    if (next_IDirect3DDevice9_Reset == NULL) {
        return E_FAIL;
    }

    gfx_d3d9_prepare_reset(self, pp);
    gfx_d3d9_log_present_params("Reset request", pp);
    hr = next_IDirect3DDevice9_Reset(self, pp);
    gfx_d3d9_complete_reset(self, pp, hr);

    return hr;
}

static HRESULT STDMETHODCALLTYPE my_IDirect3DDevice9Ex_Reset(
        IDirect3DDevice9Ex *self,
        D3DPRESENT_PARAMETERS *pp)
{
    HRESULT hr;

    if (next_IDirect3DDevice9Ex_Reset == NULL) {
        return E_FAIL;
    }

    gfx_d3d9_prepare_reset((IDirect3DDevice9 *) self, pp);
    gfx_d3d9_log_present_params("Reset(D3D9Ex) request", pp);
    hr = next_IDirect3DDevice9Ex_Reset(self, pp);
    gfx_d3d9_complete_reset((IDirect3DDevice9 *) self, pp, hr);

    return hr;
}

static HRESULT STDMETHODCALLTYPE my_IDirect3DDevice9Ex_ResetEx(
        IDirect3DDevice9Ex *self,
        D3DPRESENT_PARAMETERS *pp,
        D3DDISPLAYMODEEX *mode)
{
    HRESULT hr;

    if (next_IDirect3DDevice9Ex_ResetEx == NULL) {
        return E_FAIL;
    }

    gfx_d3d9_prepare_reset((IDirect3DDevice9 *) self, pp);
    gfx_d3d9_log_present_params("ResetEx request", pp);
    hr = next_IDirect3DDevice9Ex_ResetEx(self, pp, mode);
    gfx_d3d9_complete_reset((IDirect3DDevice9 *) self, pp, hr);

    return hr;
}

static void gfx_d3d9_before_present(
        IDirect3DDevice9 *device,
        HWND dest_window_override)
{
    HWND hwnd;

    gfx_screen_resize_handle_hotkey();

    /*
     * Overlay must resolve the real presentation window every frame because
     * some chains pass a null HWND to Present while still swapping a child or
     * recreated top-level window.
     */
    hwnd = gfx_d3d9_resolve_present_window(device, dest_window_override);

    /*
     * Apply screenresize immediately before Present so third-party overlays and
     * frame-time tools observe the final post-processed frame at the actual
     * presentation boundary instead of earlier in EndScene.
     */
    if (gfx_config.screenresize.enable || gfx_d3d9_use_backbuffer_resize()) {
        gfx_d3d9_screen_resize_end_scene(gfx_d3d9_resize);
    } else {
        gfx_d3d9_screen_resize_invalidate_runtime();
    }

    overlay_set_main_window(hwnd);
    overlay_d3d9_render(device);
}

static void gfx_d3d9_attach_runtime(HWND hwnd, IDirect3DDevice9 *device)
{
    HRESULT hr;

    overlay_set_main_window(hwnd);
    overlay_d3d9_attach_device(device, hwnd);

    hr = gfx_d3d9_screen_resize_create(&gfx_d3d9_resize, device);

    if (FAILED(hr)) {
        dprintf("Gfx: screen resize create returned %x\n", (int) hr);
    }
}

static bool gfx_d3d9_use_backbuffer_resize(void)
{
    /*
     * Only resize the real backbuffer when the window can change size at
     * runtime or when borderless mode must match the monitor dimensions.
     */
    return gfx_config.borderless_windowed
        || (gfx_config.windowed && gfx_config.framed && gfx_config.resizable);
}

static void gfx_d3d9_prepare_reset(
        IDirect3DDevice9 *device,
        D3DPRESENT_PARAMETERS *pp)
{
    gfx_d3d9_apply_present_params(gfx_d3d9_hwnd, pp);

    /*
     * screenresize uses an intermediate render target and overlay owns ImGui
     * device objects, so both need to release D3DPOOL_DEFAULT resources before
     * the real Reset / ResetEx call.
     */
    gfx_d3d9_screen_resize_on_reset(gfx_d3d9_resize);
    overlay_d3d9_pre_reset(device);
}

static void gfx_d3d9_complete_reset(
        IDirect3DDevice9 *device,
        D3DPRESENT_PARAMETERS *pp,
        HRESULT hr)
{
    if (SUCCEEDED(hr)) {
        gfx_d3d9_runtime_uses_flipex_swap = pp != NULL && pp->SwapEffect == D3DSWAPEFFECT_FLIPEX;
        overlay_d3d9_post_reset(device, hr);
        gfx_d3d9_save_present_params(pp);
    } else {
        dprintf("Gfx: Reset failed, skipping overlay post-reset (hr=%08lx)\n", hr);
    }

    gfx_d3d9_finish_reset(pp, hr);
}

bool gfx_d3d9_runtime_uses_ex(void)
{
    return gfx_d3d9_runtime_uses_ex_api;
}

bool gfx_d3d9_runtime_uses_flipex(void)
{
    return gfx_d3d9_runtime_uses_flipex_swap;
}

bool gfx_d3d9_runtime_uses_custom(void)
{
    return gfx_d3d9_runtime_uses_custom_api;
}

bool gfx_d3d9_runtime_uses_dxvk(void)
{
    return gfx_d3d9_runtime_uses_dxvk_api;
}

const char *gfx_d3d9_runtime_version(void)
{
    return gfx_d3d9_runtime_version_string;
}

const char *gfx_d3d9_runtime_module_name(void)
{
    return gfx_d3d9_runtime_module_name_string;
}

static void gfx_d3d9_finish_reset(D3DPRESENT_PARAMETERS *pp, HRESULT hr)
{
    if (SUCCEEDED(hr)) {
        gfx_d3d9_apply_window_style(gfx_d3d9_hwnd, pp);
        gfx_d3d9_screen_resize_on_reset_complete(gfx_d3d9_resize, hr);
        if (pp != NULL) {
            dprintf(
                    "Gfx: Reset succeeded, backbuffer=%ux%u\n",
                    pp->BackBufferWidth,
                    pp->BackBufferHeight);
        }
    } else {
        dprintf("Gfx: Reset failed with hr=%08lx\n", hr);
    }
}

static void gfx_d3d9_save_present_params(
        const D3DPRESENT_PARAMETERS *pp)
{
    if (pp == NULL) {
        return;
    }

    memcpy(
            &gfx_d3d9_last_present_params,
            pp,
            sizeof(gfx_d3d9_last_present_params));
    gfx_d3d9_have_last_present_params = true;
}

static HRESULT gfx_d3d9_recover_lost_device(
        IDirect3DDevice9 *device,
        bool ex)
{
    D3DPRESENT_PARAMETERS pp;
    HRESULT hr;

    if (device == NULL ||
            (ex && next_IDirect3DDevice9Ex_Reset == NULL) ||
            (!ex && next_IDirect3DDevice9_Reset == NULL)) {
        return D3DERR_DEVICELOST;
    }

    if (gfx_d3d9_recovering_lost_device) {
        return D3DERR_DEVICELOST;
    }

    if (!gfx_d3d9_have_last_present_params) {
        dprintf("Gfx: No saved D3D9 present params; cannot recover lost device\n");
        return D3DERR_DEVICELOST;
    }

    hr = IDirect3DDevice9_TestCooperativeLevel(device);

    while (hr == D3DERR_DEVICELOST) {
        Sleep(10);
        hr = IDirect3DDevice9_TestCooperativeLevel(device);
    }

    if (hr != D3DERR_DEVICENOTRESET) {
        dprintf("Gfx: Lost device is not ready for reset (hr=%08lx)\n", hr);
        return D3DERR_DEVICELOST;
    }

    pp = gfx_d3d9_last_present_params;
    gfx_d3d9_recovering_lost_device = true;

    gfx_d3d9_prepare_reset(device, &pp);
    gfx_d3d9_log_present_params("Auto-reset after DEVICELOST", &pp);

    if (ex) {
        hr = next_IDirect3DDevice9Ex_Reset((IDirect3DDevice9Ex *) device, &pp);
    } else {
        hr = next_IDirect3DDevice9_Reset(device, &pp);
    }

    gfx_d3d9_complete_reset(device, &pp, hr);

    gfx_d3d9_recovering_lost_device = false;

    if (SUCCEEDED(hr)) {
        dprintf("Gfx: D3D9 lost device reset successfully\n");
        return D3D_OK;
    }

    if (hr == D3DERR_INVALIDCALL) {
        return D3DERR_DEVICELOST;
    }

    return hr;
}

static void gfx_d3d9_apply_present_params(HWND hwnd, D3DPRESENT_PARAMETERS *pp)
{
    UINT width;
    UINT height;

    if (pp == NULL) {
        return;
    }

    pp->Windowed = TRUE;
    pp->FullScreen_RefreshRateInHz = 0;

    pp->SwapEffect = D3DSWAPEFFECT_DISCARD;

    if (gfx_config.borderless_windowed) {
        gfx_d3d9_get_target_window_size(hwnd, pp, &width, &height);

        if (width > 0 && height > 0) {
            pp->BackBufferWidth = width;
            pp->BackBufferHeight = height;
        }

        return;
    }

    if (gfx_d3d9_use_backbuffer_resize()) {
        gfx_d3d9_get_target_window_size(hwnd, pp, &width, &height);

        if (width > 0 && height > 0) {
            pp->BackBufferWidth = width;
            pp->BackBufferHeight = height;
        }
    }
}

static void gfx_d3d9_apply_window_style(HWND hwnd, D3DPRESENT_PARAMETERS *pp)
{
    UINT width;
    UINT height;

    if (hwnd == NULL) {
        return;
    }

    if (gfx_config.borderless_windowed) {
        gfx_d3d9_get_target_window_size(hwnd, pp, &width, &height);
        gfx_util_ensure_win_visible(hwnd);
        gfx_util_borderless_fullscreen_windowed(hwnd, width, height);
    } else if (gfx_config.windowed && gfx_config.framed) {
        gfx_util_frame_window(hwnd, gfx_config.resizable);
    }
}

static void gfx_d3d9_get_target_window_size(
        HWND hwnd,
        D3DPRESENT_PARAMETERS *pp,
        UINT *width,
        UINT *height)
{
    HMONITOR monitor;
    MONITORINFO info;

    assert(width != NULL);
    assert(height != NULL);

    *width = 0;
    *height = 0;

    monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
    memset(&info, 0, sizeof(info));
    info.cbSize = sizeof(info);

    if (monitor != NULL && GetMonitorInfoW(monitor, &info)) {
        *width = (UINT) (info.rcMonitor.right - info.rcMonitor.left);
        *height = (UINT) (info.rcMonitor.bottom - info.rcMonitor.top);
        return;
    }

    if (pp != NULL && pp->BackBufferWidth > 0 && pp->BackBufferHeight > 0) {
        *width = pp->BackBufferWidth;
        *height = pp->BackBufferHeight;
        return;
    }

    *width = (UINT) GetSystemMetrics(SM_CXSCREEN);
    *height = (UINT) GetSystemMetrics(SM_CYSCREEN);
}

static UINT gfx_d3d9_resolve_adapter(UINT requested, UINT max_adapter)
{
    /*
     * 配置里的显示器编号可能越界，统一在这里兜底到主显示器。
     */
    if (max_adapter == 0) {
        dprintf("Gfx: No D3D9 adapters reported. Using primary monitor\n");
        return D3DADAPTER_DEFAULT;
    }

    if (requested >= max_adapter) {
        dprintf(
                "Gfx: Requested adapter %d but maximum is %u. Using primary monitor\n",
                requested,
                (unsigned int) (max_adapter - 1));
        return D3DADAPTER_DEFAULT;
    }

    dprintf("Gfx: Using adapter %d\n", requested);

    return requested;
}

static bool gfx_d3d9_prepare_flipex_params(D3DPRESENT_PARAMETERS *pp)
{
    if (pp == NULL) {
        return false;
    }

    if (!pp->Windowed) {
        return false;
    }

    pp->SwapEffect = D3DSWAPEFFECT_FLIPEX;

    if (pp->BackBufferCount < 2) {
        pp->BackBufferCount = 2;
    }

    pp->MultiSampleType = D3DMULTISAMPLE_NONE;
    pp->MultiSampleQuality = 0;
    pp->Flags &= ~(D3DPRESENTFLAG_LOCKABLE_BACKBUFFER | D3DPRESENTFLAG_DEVICECLIP);

    return true;
}

static const char *gfx_d3d9_swap_effect_name(D3DSWAPEFFECT effect)
{
    switch (effect) {
    case D3DSWAPEFFECT_DISCARD:
        return "DISCARD";
    case D3DSWAPEFFECT_FLIP:
        return "FLIP";
    case D3DSWAPEFFECT_COPY:
        return "COPY";
    case D3DSWAPEFFECT_OVERLAY:
        return "OVERLAY";
    case D3DSWAPEFFECT_FLIPEX:
        return "FLIPEX";
    default:
        return "UNKNOWN";
    }
}

static void gfx_d3d9_log_present_params(
        const char *label,
        const D3DPRESENT_PARAMETERS *pp)
{
    if (pp == NULL) {
        dprintf("Gfx: %s: pp=NULL\n", label);
        return;
    }

    dprintf(
            "Gfx: %s: windowed=%d backbuffer=%ux%u format=%u swap=%s(%u) interval=%u flags=%08lx\n",
            label,
            pp->Windowed,
            pp->BackBufferWidth,
            pp->BackBufferHeight,
            pp->BackBufferFormat,
            gfx_d3d9_swap_effect_name(pp->SwapEffect),
            pp->SwapEffect,
            pp->PresentationInterval,
            pp->Flags);
}

static HWND gfx_d3d9_resolve_present_window(
        IDirect3DDevice9 *device,
        HWND dest_window_override)
{
    D3DDEVICE_CREATION_PARAMETERS params = {0};

    /*
     * 优先使用 Present 传入的覆盖窗口，其次回退到设备创建时的焦点窗口。
     */
    if (dest_window_override != NULL) {
        gfx_d3d9_hwnd = dest_window_override;
        return dest_window_override;
    }

    if (gfx_d3d9_hwnd != NULL) {
        return gfx_d3d9_hwnd;
    }

    if (device != NULL &&
            SUCCEEDED(IDirect3DDevice9_GetCreationParameters(device, &params)) &&
            params.hFocusWindow != NULL) {
        gfx_d3d9_hwnd = params.hFocusWindow;
        return params.hFocusWindow;
    }

    return gfx_d3d9_hwnd;
}

static void gfx_d3d9_log_hook_target(const char *name, void *target)
{
    HMODULE mod;
    wchar_t path[MAX_PATH];

    mod = NULL;
    path[0] = L'\0';

    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            (LPCWSTR) target,
            &mod)) {
        dprintf("Gfx: %s currently points to %p (module unknown)\n", name, target);
        return;
    }

    if (GetModuleFileNameW(mod, path, _countof(path)) == 0) {
        dprintf("Gfx: %s currently points to %p (module handle %p)\n", name, target, mod);
        return;
    }

    dprintf("Gfx: %s currently points to %p from %S\n", name, target, path);
}
