#include <windows.h>

#include <stdlib.h>

#include "board/io4.h"
#include "board/sg-reader.h"
#include "board/vfd.h"

#include "gfxhook/d3d9.h"
#include "gfxhook/d3d11.h"
#include "gfxhook/dxgi.h"
#include "gfxhook/gfx.h"

#include "hook/process.h"

#include "hooklib/custom_serial_hook.h"
#include "hooklib/dvd.h"
#include "hooklib/touch.h"
#include "hooklib/spike.h"

#include "cmhook/config.h"
#include "cmhook/io4.h"
#include "cmhook/cm-dll.h"

#include "platform/platform.h"

#include "unityhook/hook.h"

#include "util/dprintf.h"
#include "util/env.h"

static HMODULE cm_hook_mod;
static process_entry_t cm_startup;
static struct cm_hook_config cm_hook_cfg;

static DWORD CALLBACK cm_pre_startup(void)
{
    HRESULT hr;

    dprintf("--- Begin cm_pre_startup ---\n");

    /* Load config */

    cm_hook_config_load(&cm_hook_cfg, get_config_path());

    /* Hook Win32 APIs */

    dvd_hook_init(&cm_hook_cfg.dvd, cm_hook_mod);
    gfx_hook_init(&cm_hook_cfg.gfx);
    gfx_d3d9_hook_init(&cm_hook_cfg.gfx, cm_hook_mod);
    gfx_d3d11_hook_init(&cm_hook_cfg.gfx, cm_hook_mod);
    gfx_dxgi_hook_init(&cm_hook_cfg.gfx, cm_hook_mod);
    touch_hook_init(&cm_hook_cfg.touch, cm_hook_mod);
    custom_serial_hook_init(&cm_hook_cfg.serial);

    /* Initialize emulation hooks */

    hr = platform_hook_init(
        &cm_hook_cfg.platform,
        "SDED",
        "ACA1",
        cm_hook_mod);

    if (FAILED(hr)) {
        goto fail;
    }

    hr = sg_reader_hook_init(&cm_hook_cfg.aime, 1, cm_hook_mod);

    if (FAILED(hr)) {
        goto fail;
    }

    hr = vfd_hook_init(2);

    if (FAILED(hr)) {
        goto fail;
    }

    hr = cm_dll_init(&cm_hook_cfg.dll, cm_hook_mod);

    if (FAILED(hr)) {
        goto fail;
    }

    hr = cm_io4_hook_init(&cm_hook_cfg.io4);

    if (FAILED(hr)) {
        goto fail;
    }

    /* Initialize Unity native plugin DLL hooks

       There seems to be an issue with other DLL hooks if `LoadLibraryW` is
       hooked earlier in the `cmhook` initialization. */

    unity_hook_init(&cm_hook_cfg.unity, cm_hook_mod, NULL);

    /* Initialize debug helpers */

    spike_hook_init(get_config_path());

    dprintf("---  End  cm_pre_startup ---\n");

    /* Jump to EXE start address */

    return cm_startup();

fail:
    ExitProcess(EXIT_FAILURE);
}

BOOL WINAPI DllMain(HMODULE mod, DWORD cause, void *ctx)
{
    HRESULT hr;

    if (cause != DLL_PROCESS_ATTACH) {
        return TRUE;
    }

    cm_hook_mod = mod;

    hr = process_hijack_startup(cm_pre_startup, &cm_startup);

    if (!SUCCEEDED(hr)) {
        dprintf("Failed to hijack process startup: %x\n", (int)hr);
    }

    return SUCCEEDED(hr);
}
