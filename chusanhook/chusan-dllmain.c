#include <windows.h>

#include <stddef.h>
#include <stdlib.h>

#include "amex/amex.h"

#include "board/aime-proxy.h"
#include "board/vfd.h"

#include "chuniio/chuniio.h"

#include "chusanhook/config.h"
#include "chusanhook/chusan-play-stats.h"
#include "chusanhook/chusan-panel.h"
#include "chusanhook/jvsio.h"
#include "chusanhook/slider.h"
#include "chusanhook/led15093.h"
#include "chusanhook/window-customize.h"

#include "hook/process.h"

#include "gfxhook/d3d9.h"
#include "gfxhook/gfx.h"

#include "hooklib/serial.h"
#include "hooklib/spike.h"

#include "platform/platform.h"

#include "util/dprintf.h"
#include "util/env.h"

#include <shellscalingapi.h> // 用于 DPI 感知

#pragma comment(lib, "Shcore.lib") // 链接 Shcore 库


static HMODULE chusan_hook_mod;
static process_entry_t chusan_startup;
static struct chusan_hook_config chusan_hook_cfg;

void SetDpiAwareness() {
    HMODULE hShcore = LoadLibraryA("Shcore.dll");
    if (hShcore) {
        typedef HRESULT(WINAPI *SetProcessDpiAwarenessFunc)(PROCESS_DPI_AWARENESS);
        SetProcessDpiAwarenessFunc pSetProcessDpiAwareness =
            (SetProcessDpiAwarenessFunc)GetProcAddress(hShcore, "SetProcessDpiAwareness");

        if (pSetProcessDpiAwareness) {
            HRESULT hr = pSetProcessDpiAwareness(PROCESS_SYSTEM_DPI_AWARE);
            if (hr == S_OK) {
                dprintf("Chusan: [INFO] DPI awareness set to system level.\n");
            } else if (hr == E_ACCESSDENIED) {
                dprintf("Chusan: [WARNING] DPI awareness change denied. It might already be set.\n");
            } else {
                dprintf("Chusan: [ERROR] Failed to set DPI awareness. HRESULT: %lx\n", (unsigned long)hr);
            }
        } else {
            dprintf("Chusan: [ERROR] SetProcessDpiAwareness not found. Using fallback.\n");
        }

        FreeLibrary(hShcore);
    } else {
        dprintf("Chusan: [ERROR] Shcore.dll not loaded. Using fallback.\n");
    }
}

static DWORD CALLBACK chusan_pre_startup(void)
{
    HMODULE d3dc;
    HMODULE dbghelp;
    HRESULT hr;

    dprintf("--- Begin chusan_pre_startup ---\n");

    // dprintf("\n\nfufubot Team Segatools\n\n\n");

    /* Pin the D3D shader compiler. This makes startup much faster. */

    SetDpiAwareness();

    d3dc = LoadLibraryW(L"D3DCompiler_43.dll");

    if (d3dc != NULL) {
        dprintf("Pinned shader compiler, hMod=%p\n", d3dc);
    } else {
        dprintf("Failed to load shader compiler!\n");
    }

    /* Pin dbghelp so the path hooks apply to it. */

    dbghelp = LoadLibraryW(L"dbghelp.dll");

    if (dbghelp != NULL) {
        dprintf("Pinned debug helper library, hMod=%p\n", dbghelp);
    } else {
        dprintf("Failed to load debug helper library!\n");
    }

    /* Disable Sleep And Set Process To High Priorty Class */
    SetThreadExecutionState(ES_DISPLAY_REQUIRED | ES_CONTINUOUS);
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);


    /* Config load */

    chusan_hook_config_load(&chusan_hook_cfg, get_config_path());
    chusan_window_customize_init(&chusan_hook_cfg.chusan_window);

    /* Hook Win32 APIs */

    gfx_hook_init(&chusan_hook_cfg.gfx);
    gfx_d3d9_hook_init(&chusan_hook_cfg.gfx, chusan_hook_mod);
    serial_hook_init();

    /* Initialize emulation hooks */

    hr = platform_hook_init(
        &chusan_hook_cfg.platform,
        "SDHD",
        "ACA2",
        chusan_hook_mod);

    if (FAILED(hr)) {
        goto fail;
    }

    hr = chuni_dll_init(&chusan_hook_cfg.dll, chusan_hook_mod);

    if (FAILED(hr)) {
        goto fail;
    }

    hr = slider_hook_init(&chusan_hook_cfg.slider);

    if (FAILED(hr)) {
        goto fail;
    }

    hr = chusan_jvsio_init();

    if (FAILED(hr)) {
        goto fail;
    }

    /* HOOK LED板子 */

    hr = led15093_hook_init(&chusan_hook_cfg.led);

    if (FAILED(hr)) {
        goto fail;
    }

    chusan_panel_register();
    chusan_play_stats_init();

    hr = aime_proxy_init(&chusan_hook_cfg.aime.dll, chusan_hook_mod);

    if (FAILED(hr)) {
        goto fail;
    }

    /* Initialize debug helpers */

    spike_hook_init(get_config_path());

    dprintf("---  End  chusan_pre_startup ---\n");

    /* Jump to EXE start address */

    return chusan_startup();

fail:
    ExitProcess(EXIT_FAILURE);
}

BOOL WINAPI DllMain(HMODULE mod, DWORD cause, void *ctx)
{
    HRESULT hr;

    if (cause != DLL_PROCESS_ATTACH) {
        return TRUE;
    }

    chusan_hook_mod = mod;

    hr = process_hijack_startup(chusan_pre_startup, &chusan_startup);

    if (!SUCCEEDED(hr)) {
        dprintf("Failed to hijack process startup: %x\n", (int) hr);
    }

    return SUCCEEDED(hr);
}
