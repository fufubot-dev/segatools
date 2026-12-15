#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <wchar.h>

#include "hook/table.h"
#include "hook/iohook.h"

#include "hooklib/dll.h"
#include "hooklib/path.h"

#include "util/dprintf.h"

#include "doorstop.h"
#include "hook.h"

static bool unity_hook_initted;
static struct unity_config unity_config;

static const wchar_t *target_modules[] = {
    L"UnityPlayer.dll",
    L"mono.dll",
    L"mono-2.0-bdwgc.dll",
    L"cri_ware_unity.dll",
    L"amdaemon_api.dll",
    L"SerialPortAPI.dll",
    L"C300usb.dll",
    L"C300FWDLusb.dll",
    L"apmled.dll",
    L"HKBSys_api.dll",
    L"amptw.dll",
    L"apmmount.dll",
    L"abaasgs.dll",
    L"AVProVideo.dll",
    L"Audio360.dll",
};

static const size_t target_modules_len = _countof(target_modules);

static void dll_hook_insert_hooks(HMODULE target);

static unity_hook_callback_func hook_load_callback;

static HMODULE WINAPI hook_LoadLibraryW(const wchar_t *name);
static HMODULE (WINAPI *next_LoadLibraryW)(const wchar_t *name);
static HMODULE WINAPI hook_LoadLibraryExW(const wchar_t *name, HANDLE  hFile, DWORD   dwFlags);
static HMODULE (WINAPI *next_LoadLibraryExW)(const wchar_t *name, HANDLE  hFile, DWORD   dwFlags);

static const struct hook_symbol unity_kernel32_syms[] = {
    {
        .name = "LoadLibraryW",
        .patch = hook_LoadLibraryW,
        .link = (void **) &next_LoadLibraryW,
    }, {
        .name  = "LoadLibraryExW",
        .patch = hook_LoadLibraryExW,
        .link  = (void **) &next_LoadLibraryExW,
    }
};


void unity_hook_init(const struct unity_config *cfg, HINSTANCE self, unity_hook_callback_func callback) {
    assert(cfg != NULL);

    if (!cfg->enable) {
        return;
    }

    if (unity_hook_initted) {
        return;
    }

    memcpy(&unity_config, cfg, sizeof(*cfg));
    dll_hook_insert_hooks(NULL);

    /* Unity 2017.3+ loads Mono from statically imported UnityPlayer.dll. */
    {
        HMODULE unity_player = GetModuleHandleW(L"UnityPlayer.dll");
        if (unity_player != NULL) {
            dll_hook_insert_hooks(unity_player);
            path_hook_insert_hooks(unity_player);
        }
    }

    hook_load_callback = callback;

    unity_hook_initted = true;
    dprintf("Unity: Hook enabled.\n");
}

static void dll_hook_insert_hooks(HMODULE target) {
    hook_table_apply(
        target,
        "kernel32.dll",
        unity_kernel32_syms,
        _countof(unity_kernel32_syms));
}

static void unity_handle_loaded_module(
        const wchar_t *name,
        HMODULE result,
        bool already_loaded)
{
    const wchar_t *name_end;
    const wchar_t *target_module;
    size_t name_len;
    size_t target_module_len;

    if (already_loaded || result == NULL || name == NULL) {
        return;
    }

    name_len = wcslen(name);

    // mono entrypoint for injecting target_assembly
    if (GetProcAddress(result, "mono_jit_init_version")) {
        doorstop_mono_hook_init(&unity_config, result);
    }

    for (size_t i = 0; i < target_modules_len; i++) {
        target_module = target_modules[i];
        target_module_len = wcslen(target_module);

        if (name_len < target_module_len) {
            continue;
        }

        name_end = &name[name_len - target_module_len];

        if (_wcsicmp(name_end, target_module) != 0) {
            continue;
        }

        dprintf("Unity: Loaded %S\n", target_module);

        dll_hook_insert_hooks(result);
        path_hook_insert_hooks(result);

        if (hook_load_callback != NULL) {
            hook_load_callback(result, target_module);
        }
    }
}

static HMODULE WINAPI hook_LoadLibraryExW(
        const wchar_t *name,
        HANDLE hFile,
        DWORD dwFlags)
{
    bool already_loaded;
    HMODULE result;

    if (name == NULL) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }

    already_loaded = GetModuleHandleW(name) != NULL;
    result = next_LoadLibraryExW(name, hFile, dwFlags);

    if ((dwFlags & (LOAD_LIBRARY_AS_DATAFILE |
            LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE |
            LOAD_LIBRARY_AS_IMAGE_RESOURCE)) == 0) {
        unity_handle_loaded_module(name, result, already_loaded);
    }

    return result;
}

static HMODULE WINAPI hook_LoadLibraryW(const wchar_t *name)
{
    bool already_loaded;
    HMODULE result;

    if (name == NULL) {
        SetLastError(ERROR_INVALID_PARAMETER);

        return NULL;
    }

    // Check if the module is already loaded
    already_loaded = GetModuleHandleW(name) != NULL;

    // Must call the next handler so the DLL reference count is incremented
    result = next_LoadLibraryW(name);
    unity_handle_loaded_module(name, result, already_loaded);

    return result;
}
